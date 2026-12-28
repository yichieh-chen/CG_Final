#include "render/GpuTimer.h"

#include <numeric>
#include <utility>

namespace {

// When the GPU falls this far behind, frames go unmeasured until it has caught up.
constexpr size_t kMaxWaiting = 8;
constexpr double kSmoothing = 0.1;

} // namespace

const char* framePassName(FramePass pass)
{
    switch (pass) {
    case FramePass::Ripples: return "Ripple simulation";
    case FramePass::Shadows: return "Shadow map";
    case FramePass::WaterMaps: return "Waves and caustics";
    case FramePass::Reflection: return "Reflection";
    case FramePass::Refraction: return "Refraction";
    case FramePass::Scene: return "Main scene";
    case FramePass::Water: return "Water surface";
    case FramePass::Post: return "Particles and post";
    case FramePass::Interface: return "Panel";
    case FramePass::Count: break;
    }
    return "";
}

double totalTime(const PassTimes& times)
{
    return std::accumulate(times.begin(), times.end(), 0.0);
}

GpuTimer::GpuTimer()
{
    GLint bits = 0;
    glGetQueryiv(GL_TIME_ELAPSED, GL_QUERY_COUNTER_BITS, &bits);
    m_available = bits > 0;
}

GpuTimer::~GpuTimer()
{
    end();
    m_waiting.push_back(std::move(m_current));
    for (const std::vector<Segment>& frame : m_waiting) {
        for (const Segment& segment : frame)
            glDeleteQueries(1, &segment.query);
    }
    glDeleteQueries(static_cast<GLsizei>(m_free.size()), m_free.data());
}

void GpuTimer::begin(FramePass pass)
{
    end();
    if (!m_available || m_waiting.size() >= kMaxWaiting)
        return;
    if (m_free.empty()) {
        m_free.push_back(0);
        glGenQueries(1, &m_free.back());
    }
    m_current.push_back({m_free.back(), pass});
    m_free.pop_back();
    glBeginQuery(GL_TIME_ELAPSED, m_current.back().query);
    m_running = true;
}

void GpuTimer::end()
{
    if (m_running)
        glEndQuery(GL_TIME_ELAPSED);
    m_running = false;
}

void GpuTimer::endFrame()
{
    end();
    if (!m_current.empty()) {
        m_waiting.push_back(std::move(m_current));
        m_current.clear();
    }
    collect(false);
}

void GpuTimer::collect(bool wait)
{
    while (!m_waiting.empty()) {
        const std::vector<Segment>& frame = m_waiting.front();
        if (!wait) {
            GLint ready = GL_FALSE;
            glGetQueryObjectiv(frame.back().query, GL_QUERY_RESULT_AVAILABLE, &ready); // the last one to finish
            if (!ready)
                return;
        }
        PassTimes times{};
        for (const Segment& segment : frame) {
            GLuint64 nanoseconds = 0;
            glGetQueryObjectui64v(segment.query, GL_QUERY_RESULT, &nanoseconds);
            times[static_cast<size_t>(segment.pass)] += static_cast<double>(nanoseconds) * 1e-6;
            m_free.push_back(segment.query);
        }
        m_waiting.pop_front();
        m_lastFrame = totalTime(times);
        for (size_t i = 0; i < times.size(); ++i) {
            m_sum[i] += times[i];
            m_smoothed[i] += (times[i] - m_smoothed[i]) * (m_summedFrames == 0 ? 1.0 : kSmoothing);
        }
        ++m_summedFrames;
    }
}

void GpuTimer::resetSum()
{
    finish();
    m_sum = {};
    m_summedFrames = 0;
}

void GpuTimer::finish()
{
    collect(true);
}
