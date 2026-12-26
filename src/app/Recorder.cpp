#include "app/Recorder.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>

namespace fs = std::filesystem;

namespace {

constexpr int kJpgQuality = 95; // above 90 the colours are as sharp as the brightness
constexpr float kFadeOut = 1.5f; // seconds at the end of the sound, or the music would break off
constexpr const char* kUnfinished = ".part"; // at the end of a name, so that nobody takes half a file for a whole one

std::atomic<bool> g_stopped{false};

void onInterrupt(int)
{
    g_stopped = true;
}

// Ctrl+C ends the recording after the picture that is being drawn.
class InterruptGuard {
public:
    InterruptGuard() : m_previous(std::signal(SIGINT, onInterrupt)) { g_stopped = false; }
    ~InterruptGuard() { std::signal(SIGINT, m_previous == SIG_ERR ? SIG_DFL : m_previous); }
    InterruptGuard(const InterruptGuard&) = delete;
    InterruptGuard& operator=(const InterruptGuard&) = delete;

private:
    void (*m_previous)(int);
};

[[noreturn]] void failToWrite(const std::string& path)
{
    std::error_code error;
    const fs::space_info space = fs::space(fs::absolute(path).parent_path(), error);
    if (!error && space.available < 50'000'000)
        throw std::runtime_error("cannot write " + path + ": the disk is full. Make room, then use the same command with --continue.");
    throw std::runtime_error("cannot write " + path + ". Is the folder there, and may you write in it?");
}

bool endsWith(const std::string& text, const std::string& end)
{
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

// The file appears under its name when it is complete.
void saveBytes(const std::string& bytes, const std::string& path)
{
    const std::string unfinished = path + kUnfinished;
    std::ofstream file(unfinished, std::ios::binary);
    file << bytes;
    file.close();
    std::error_code error;
    if (file)
        fs::rename(unfinished, path, error);
    if (!file || error) {
        fs::remove(unfinished, error);
        failToWrite(path);
    }
}

// A fast graphics card draws a picture sooner than one thread can compress it, so several share this.
class PictureWriter {
public:
    PictureWriter()
    {
        const unsigned cores = std::max(std::thread::hardware_concurrency(), 2u);
        for (unsigned i = 0; i < std::min(cores - 1, 8u); ++i)
            m_threads.emplace_back([this] { work(); });
    }
    ~PictureWriter() { join(); }
    PictureWriter(const PictureWriter&) = delete;
    PictureWriter& operator=(const PictureWriter&) = delete;

    void save(Picture picture, std::string path) // waits while there is enough to do; throws when a picture before failed
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_taken.wait(lock, [this] { return m_waiting.size() < m_threads.size() || m_error; });
        if (m_error)
            std::rethrow_exception(m_error);
        m_waiting.push({std::move(picture), std::move(path)});
        m_added.notify_one();
    }
    void finish() // waits for all pictures
    {
        join();
        if (m_error)
            std::rethrow_exception(m_error);
    }

private:
    struct Job {
        Picture picture;
        std::string path;
    };

    void work()
    {
        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_added.wait(lock, [this] { return !m_waiting.empty() || m_closing; });
                if (m_waiting.empty())
                    return;
                job = std::move(m_waiting.front());
                m_waiting.pop();
            }
            m_taken.notify_one();
            try {
                savePicture(job.picture, job.path);
            } catch (...) {
                const std::lock_guard<std::mutex> lock(m_mutex);
                m_error = std::current_exception();
                m_taken.notify_one();
            }
        }
    }
    void join()
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_closing = true;
        }
        m_added.notify_all();
        for (std::thread& thread : m_threads)
            thread.join();
        m_threads.clear();
    }

    std::mutex m_mutex;
    std::condition_variable m_added;
    std::condition_variable m_taken;
    std::queue<Job> m_waiting;
    std::exception_ptr m_error;
    bool m_closing = false;
    std::vector<std::thread> m_threads;
};

// The lowest byte first.
void append(std::string& bytes, std::uint32_t value, int count)
{
    for (int i = 0; i < count; ++i)
        bytes += static_cast<char>((value >> (8 * i)) & 0xff);
}

double secondsSince(std::chrono::steady_clock::time_point begin)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
}

std::string minutes(double seconds)
{
    char text[32];
    const int whole = static_cast<int>(std::lround(seconds));
    std::snprintf(text, sizeof(text), "%d:%02d", whole / 60, whole % 60);
    return text;
}

} // namespace

void savePicture(const Picture& picture, const std::string& path)
{
    std::string bytes;
    const auto collect = [](void* context, void* data, int size) {
        static_cast<std::string*>(context)->append(static_cast<const char*>(data), static_cast<size_t>(size));
    };
    // The bottom row is the first one in memory, so the rows are read backwards.
    const int stride = 3 * picture.width;
    const unsigned char* top = picture.rgb.data() + static_cast<std::ptrdiff_t>(stride) * (picture.height - 1);
    const bool good = endsWith(path, ".jpg") || endsWith(path, ".jpeg")
                          ? stbi_write_jpg_strided_to_func(collect, &bytes, picture.width, picture.height, 3, top, -stride, kJpgQuality) != 0
                          : stbi_write_png_to_func(collect, &bytes, picture.width, picture.height, 3, top, -stride) != 0;
    if (!good)
        throw std::runtime_error("cannot compress " + path);
    saveBytes(bytes, path);
}

WavFile::WavFile(const std::string& path, std::int64_t samples) : m_path(path), m_file(path + kUnfinished, std::ios::binary)
{
    constexpr std::uint32_t kRate = synth::kSampleRate;
    constexpr std::uint32_t kBytes = 4; // of a sample: two channels with 16 bit each
    const std::uint32_t size = static_cast<std::uint32_t>(samples) * kBytes;
    std::string header = "RIFF";
    append(header, 36 + size, 4);
    header += "WAVEfmt ";
    append(header, 16, 4); // bytes until "data"
    append(header, 1, 2);  // plain numbers
    append(header, 2, 2);
    append(header, kRate, 4);
    append(header, kRate * kBytes, 4);
    append(header, kBytes, 2);
    append(header, 16, 2);
    header += "data";
    append(header, size, 4);
    m_file << header;
    if (!m_file)
        failToWrite(m_path);
}

WavFile::~WavFile()
{
    if (!m_file.is_open())
        return;
    m_file.close(); // it was not finished
    std::error_code ignored;
    fs::remove(m_path + kUnfinished, ignored);
}

void WavFile::write(const float* stereo, int samples)
{
    std::string bytes;
    bytes.reserve(4 * static_cast<size_t>(samples));
    for (int i = 0; i < 2 * samples; ++i) {
        const long value = std::lround(32767.0f * std::clamp(stereo[i], -1.0f, 1.0f));
        append(bytes, static_cast<std::uint32_t>(value), 2);
    }
    m_file << bytes;
    if (!m_file)
        failToWrite(m_path);
}

void WavFile::close()
{
    m_file.close();
    std::error_code error;
    if (m_file)
        fs::rename(m_path + kUnfinished, m_path, error);
    if (!m_file || error)
        failToWrite(m_path);
}

Recorder::Recorder(RecordOptions options, int steps) : m_options(std::move(options))
{
    m_pictures = std::max(steps / stepsPerPicture(), 1);
    m_options.lastPicture = std::min(m_options.lastPicture, m_pictures - 1);
    if (m_options.firstPicture > m_options.lastPicture)
        throw std::runtime_error("there are only the pictures 0 to " + std::to_string(m_pictures - 1));
}

std::int64_t Recorder::samplesUntil(int picture) const
{
    return static_cast<std::int64_t>(picture) * stepsPerPicture() * kSamplesPerStep;
}

std::string Recorder::pictureFile(int picture) const
{
    if (!m_options.still.empty())
        return m_options.still;
    char name[32];
    std::snprintf(name, sizeof(name), "%06d.%s", picture, m_options.png ? "png" : "jpg");
    return (fs::path(m_options.folder) / name).string();
}

std::string Recorder::soundFile() const
{
    std::string name = "sound";
    if (isSoundOfPart()) // must not take the place of the whole one
        name += "_" + std::to_string(m_options.firstPicture) + "_" + std::to_string(m_options.lastPicture);
    return (fs::path(m_options.folder) / (name + ".wav")).string();
}

bool Recorder::isSoundOfPart() const
{
    return m_options.soundOnly && (m_options.firstPicture > 0 || m_options.lastPicture < m_pictures - 1);
}

bool Recorder::isWanted(int picture) const
{
    if (!m_options.still.empty())
        return picture == m_pictures - 1;
    return !m_options.soundOnly && picture >= m_options.firstPicture && picture <= m_options.lastPicture
        && !(m_options.resume && fs::exists(pictureFile(picture)));
}

void Recorder::prepareFolder() const
{
    std::error_code error;
    fs::create_directories(m_options.folder, error);
    if (error)
        throw std::runtime_error("cannot make the folder " + m_options.folder + ": " + error.message());
}

bool Recorder::run(const Program& program)
{
    const bool still = !m_options.still.empty();
    if (!still)
        prepareFolder();
    std::vector<int> wanted;
    for (int picture = 0; picture < m_pictures; ++picture) {
        if (isWanted(picture))
            wanted.push_back(picture);
    }

    // Alone, the sound may be that of a part. Beside pictures it is always the whole.
    const int soundBegin = m_options.soundOnly ? m_options.firstPicture : 0;
    const int soundEnd = !savesSound(m_options) ? 0 : m_options.soundOnly ? m_options.lastPicture + 1 : m_pictures;
    std::unique_ptr<WavFile> sound;
    if (savesSound(m_options))
        sound = std::make_unique<WavFile>(soundFile(), samplesUntil(soundEnd) - samplesUntil(soundBegin));
    if (!still)
        std::printf("%d pictures of %d x %d at %d per second: %s minutes\n", m_pictures, m_options.width, m_options.height, m_options.fps, minutes(static_cast<double>(m_pictures) / m_options.fps).c_str());

    const InterruptGuard guard;
    PictureWriter writer;
    std::vector<float> samples(2 * static_cast<size_t>(kSamplesPerStep));
    const auto begin = std::chrono::steady_clock::now();
    auto drawing = begin; // of the first picture; the silent way to it must not count for the time left
    const int skipped = sound || wanted.empty() ? 0 : program.skip(wanted.front() * stepsPerPicture());
    const int end = std::max(wanted.empty() ? 0 : wanted.back() + 1, soundEnd);
    size_t done = 0;
    for (int picture = skipped / stepsPerPicture(); picture < end; ++picture) {
        if (g_stopped) {
            writer.finish();
            std::printf("\nStopped. The same command with --continue goes on from here.\n");
            return false;
        }
        for (int step = 0; step < stepsPerPicture(); ++step) {
            if (picture * stepsPerPicture() + step < skipped)
                continue;
            program.step();
            if (!sound)
                continue;
            program.sound(samples.data(), kSamplesPerStep);
            if (picture < soundBegin || picture >= soundEnd)
                continue;
            const std::int64_t left = samplesUntil(m_pictures) - samplesUntil(picture) - step * kSamplesPerStep;
            for (int i = 0; i < kSamplesPerStep; ++i) {
                const float fade = std::min(static_cast<float>(left - i) / (kFadeOut * synth::kSampleRate), 1.0f);
                samples[static_cast<size_t>(2 * i)] *= fade;
                samples[static_cast<size_t>(2 * i + 1)] *= fade;
            }
            sound->write(samples.data(), kSamplesPerStep);
        }
        if (done == wanted.size())
            continue;
        if (picture == wanted[done]) {
            if (done == 0)
                drawing = std::chrono::steady_clock::now();
            writer.save(program.draw(), pictureFile(picture));
            ++done;
            if (!still)
                showProgress(static_cast<int>(done), static_cast<int>(wanted.size()), secondsSince(drawing));
        } else if (wanted[done] <= picture + program.dependentSteps() / stepsPerPicture()) {
            program.draw();
        }
    }
    writer.finish();
    if (sound)
        sound->close();
    if (!still)
        finish(static_cast<int>(done), secondsSince(begin));
    return true;
}

void Recorder::showProgress(int done, int wanted, double seconds) const
{
    const double each = seconds / done;
    // Whatever is printed next takes the place of this line.
    std::printf("%d of %d pictures, %.2f s each, %s left   \r", done, wanted, each, minutes(each * (wanted - done)).c_str());
    std::fflush(stdout);
}

int Recorder::missingPictures() const
{
    int missing = 0;
    for (int picture = 0; picture < m_pictures; ++picture)
        missing += fs::exists(pictureFile(picture)) ? 0 : 1;
    return missing;
}

std::string Recorder::movieCommand() const
{
    const fs::path folder = fs::path(m_options.folder);
    const std::string pictures = (folder / (m_options.png ? "%06d.png" : "%06d.jpg")).string();
    fs::path movie = m_options.movie;
    if (movie.empty())
        movie = folder.has_filename() ? folder : folder.parent_path(); // without the last slash
    if (m_options.movie.empty())
        movie += ".mp4";
    // Players take the colours of a large picture for BT.709, so they are converted to that.
    return "ffmpeg -y -hide_banner -loglevel warning -stats -framerate " + std::to_string(m_options.fps) + " -i \"" + pictures + "\" -i \"" + soundFile() + "\" -frames:v " + std::to_string(m_pictures)
        + " -vf scale=out_color_matrix=bt709:out_range=tv -c:v libx264 -preset slow -crf 18 -pix_fmt yuv420p"
          " -colorspace bt709 -color_primaries bt709 -color_trc bt709 -c:a aac -b:a 192k -movflags +faststart \"" + movie.string() + "\"";
}

void Recorder::finish(int done, double seconds) const
{
    const std::string pictures = std::to_string(done) + " pictures";
    const std::string saved = m_options.soundOnly ? "the sound" : savesSound(m_options) ? pictures + " and the sound" : pictures;
    std::printf("\nSaved %s in %s after %s minutes.\n", saved.c_str(), m_options.folder.c_str(), minutes(seconds).c_str());
    if (isSoundOfPart())
        return;
    const int missing = missingPictures();
    const bool complete = missing == 0 && fs::exists(soundFile());
    if (missing > 0)
        std::printf("%d of all %d pictures are still missing.\n", missing, m_pictures);
    if (!complete || m_options.movie.empty()) {
        std::printf("%s this command makes the video:\n\n%s\n\n", complete ? "Now" : "When everything is there,", movieCommand().c_str());
        return;
    }
    std::fflush(stdout);
    if (std::system(movieCommand().c_str()) != 0)
        throw std::runtime_error("ffmpeg has not made " + m_options.movie + ". Is it installed? All pictures are kept; the command was\n" + movieCommand());
    std::printf("Made %s.\n", m_options.movie.c_str());
}
