// Stickers on the train: the art, the cut-out of the surface, dragging with the mouse and the file.
#include "check.h"
#include "core/Assets.h"
#include "core/StickerArt.h"
#include "render/RenderTypes.h"
#include "ui/StickerTool.h"
#include "world/Stickers.h"
#include "world/World.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace {

const glm::vec2 kWindow(1280.0f, 720.0f);

// A ray from the side at a point of a car.
Ray fromSide(float side, float y, float z) { return {{side * 20.0f, y, z}, {-side, 0.0f, 0.0f}}; }

Sticker placed(int body, const Ray& ray, float size)
{
    const auto hit = stickers::hitSurface(stickers::carBody(body), ray);
    CHECK(hit);
    Sticker s;
    s.picture = "star";
    s.body = body;
    s.size = size;
    s.position = hit->position;
    s.normal = stickers::meanNormal(stickers::carBody(body), ray, *hit, size);
    s.up = glm::normalize(glm::vec3(0, 1, 0) - s.normal.y * s.normal);
    return s;
}

PassView viewOf(const World& world, int car, float side)
{
    const glm::mat4 body = world.train.carPose(world.track, car).body;
    const glm::vec3 target(body * glm::vec4(0.0f, 4.0f, 0.0f, 1.0f));
    PassView view;
    view.eye = target + 19.0f * side * glm::vec3(body[0]) + glm::vec3(0.0f, 4.0f, 0.0f);
    view.view = glm::lookAt(view.eye, target, glm::vec3(0, 1, 0));
    view.projection = glm::perspective(0.87f, kWindow.x / kWindow.y, 0.5f, 1500.0f);
    return view;
}

glm::vec2 onScreen(const World& world, const PassView& view, const Sticker& s)
{
    const auto car = stickers::carOfBody(s.body, world.train.carCount());
    CHECK(car);
    const glm::mat4 body = world.train.carPose(world.track, *car).body;
    const auto at = toScreen(glm::vec3(body * glm::vec4(s.position, 1.0f)), kWindow, view.view, view.projection);
    CHECK(at);
    return *at;
}

void testArt()
{
    CHECK(stickerart::names().size() >= 8);
    for (const std::string& name : stickerart::names()) {
        const stickerart::Image image = stickerart::draw(name, 64);
        CHECK(image.size == 64 && image.rgba.size() == 64u * 64u * 4u);
        CHECK(image.rgba[3] == 0 && image.rgba[4 * (64 * 32 + 32) + 3] == 255); // a corner and the middle
        for (int i = 0; i < 64; ++i) // nothing is cut off by the edge
            CHECK(image.rgba[static_cast<size_t>(4 * i + 3)] == 0 && image.rgba[static_cast<size_t>(4 * 64 * i + 3)] == 0);
    }
    CHECK(stickerart::draw("no such sticker", 64).rgba.empty());

    // A wide red picture: in the middle of a square, with nothing above and below.
    std::vector<std::uint8_t> red;
    for (int i = 0; i < 300 * 100; ++i)
        red.insert(red.end(), {255, 0, 0, 255});
    for (const int most : {1024, 64}) {
        const stickerart::Image image = stickerart::fit(red.data(), 300, 100, most);
        CHECK(image.size == std::min(most, 304));
        const auto pixel = [&](int x, int y) { return &image.rgba[static_cast<size_t>(4 * (y * image.size + x))]; };
        const int half = image.size / 2;
        CHECK(pixel(half, half)[0] == 255 && pixel(half, half)[1] == 0 && pixel(half, half)[3] == 255);
        CHECK(pixel(half, 1)[3] == 0 && pixel(half, image.size - 2)[3] == 0 && pixel(0, half)[3] == 0);
    }
}

void testBodies()
{
    CHECK(stickers::bodyOfCar(0, 1) == 0 && stickers::bodyOfCar(0, 4) == 0);
    CHECK(stickers::bodyOfCar(1, 4) == 1 && stickers::bodyOfCar(3, 4) == stickers::kCaboose);
    for (int cars = 1; cars <= 8; ++cars)
        for (int car = 0; car < cars; ++car)
            CHECK(stickers::carOfBody(stickers::bodyOfCar(car, cars), cars) == car);
    CHECK(!stickers::carOfBody(2, 3) && !stickers::carOfBody(stickers::kCaboose, 1));
}

// Every part lies on the skin of the car, in the square, and the uv says where.
void testCutOut()
{
    struct Case { int body; float y, z, size; };
    for (const Case& c : {Case{0, 5.0f, 1.0f, 2.0f}, Case{0, 5.0f, -3.0f, 3.0f}, Case{1, 3.1f, 0.5f, 1.4f}, Case{stickers::kCaboose, 4.6f, 1.2f, 2.5f}}) {
        for (const float side : {1.0f, -1.0f}) {
            const Sticker s = placed(c.body, fromSide(side, c.y, c.z), c.size);
            CHECK(s.normal.x * side > 0.7f);
            CHECK(std::abs(glm::dot(s.up, s.normal)) < 1e-4f && std::abs(glm::length(s.right()) - 1.0f) < 1e-4f);
            const MeshData mesh = stickers::cutOut(stickers::carBody(c.body), s);
            CHECK(!mesh.indices.empty());
            float area = 0.0f; // as seen along the normal
            for (size_t i = 0; i < mesh.indices.size(); i += 3) {
                const glm::vec3 a = mesh.vertices[mesh.indices[i]].position, b = mesh.vertices[mesh.indices[i + 1]].position, p = mesh.vertices[mesh.indices[i + 2]].position;
                area += 0.5f * glm::dot(glm::cross(b - a, p - a), s.normal);
            }
            CHECK(area > 0.8f * c.size * c.size);
            for (const Vertex& v : mesh.vertices) {
                CHECK(v.uv.x > -1e-3f && v.uv.x < 1.001f && v.uv.y > -1e-3f && v.uv.y < 1.001f);
                const glm::vec3 d = v.position - s.position;
                CHECK(std::abs(glm::dot(d, s.right()) / s.size + 0.5f - v.uv.x) < 1e-3f);
            }
            // Text must not be mirrored: right in the picture is right for somebody who stands in front of it.
            CHECK(glm::dot(glm::cross(s.right(), s.up), s.normal) > 0.99f);
        }
    }
}

// The mouse takes a star from the sheet, drags it along the train and onto the next car.
void testDragging()
{
    World world;
    world.train.place(world.track, 0.29f * world.track.length());
    StickerTool tool;
    tool.start(world);
    for (const float side : {1.0f, -1.0f}) {
        world.stickers.clear();
        tool.commit(world);
        const PassView view = viewOf(world, 0, side);
        StickerTool::Mouse mouse;
        mouse.down = mouse.overUi = true;
        mouse.position = {100.0f, 300.0f};
        tool.takeFromSheet("star");
        tool.update(world, view, kWindow, mouse);
        CHECK(world.stickers.empty()); // still over the panel
        mouse.overUi = false;
        mouse.position = {640.0f, 360.0f};
        tool.update(world, view, kWindow, mouse);
        CHECK(world.stickers.size() == 1 && tool.dragging() && world.stickers[0].body == 0);

        // It follows the mouse all over the train, without a jump.
        const float step = 4.0f;
        glm::vec3 before = world.stickers[0].position;
        int moved = 0;
        for (float x = 640.0f; x > 440.0f; x -= step) {
            mouse.position.x = x;
            tool.update(world, view, kWindow, mouse);
            const Sticker& s = world.stickers[0];
            CHECK(std::abs(glm::length(s.normal) - 1.0f) < 1e-3f && std::abs(glm::dot(s.up, s.normal)) < 1e-3f);
            moved += s.position != before ? 1 : 0;
            if (s.position != before)
                CHECK(glm::distance(onScreen(world, view, s), mouse.position) < 1.0f);
            before = s.position;
        }
        CHECK(moved > 20);
        mouse.position = {640.0f, 5.0f}; // the sky: it waits where it was
        tool.update(world, view, kWindow, mouse);
        CHECK(world.stickers[0].position == before);
        mouse.down = false;
        tool.update(world, view, kWindow, mouse);
        tool.commit(world);
        CHECK(!tool.dragging() && tool.canUndo());

        // Taken beside its middle it does not jump, and it keeps its turn.
        tool.turn(world, 0.5f);
        const Sticker rest = world.stickers[0];
        const glm::vec2 middle = onScreen(world, view, rest);
        mouse.position = middle + glm::vec2(12.0f, 8.0f);
        mouse.pressed = mouse.down = true;
        tool.update(world, view, kWindow, mouse);
        CHECK(tool.selected() == 0 && tool.dragging() && world.stickers[0] == rest);
        mouse.pressed = false;
        mouse.position.x += 1.0f;
        tool.update(world, view, kWindow, mouse);
        CHECK(glm::distance(onScreen(world, view, world.stickers[0]), middle + glm::vec2(1.0f, 0.0f)) < 1.5f);
        CHECK(glm::dot(world.stickers[0].up, rest.up) > 0.97f);

        // To the car behind.
        const glm::mat4 next = world.train.carPose(world.track, 1).body;
        const auto target = toScreen(glm::vec3(next * glm::vec4(side * 2.8f, 3.0f, 2.0f, 1.0f)), kWindow, view.view, view.projection);
        CHECK(target);
        mouse.position = *target;
        tool.update(world, view, kWindow, mouse);
        CHECK(world.stickers[0].body == 1);
        mouse.down = false;
        tool.update(world, view, kWindow, mouse);

        // The wheel over it changes its size, elsewhere it belongs to the camera.
        mouse.position = onScreen(world, view, world.stickers[0]);
        mouse.wheel = 1.0f;
        const float size = world.stickers[0].size;
        CHECK(tool.update(world, view, kWindow, mouse) && world.stickers[0].size > size);
        mouse.position = {640.0f, 5.0f};
        CHECK(!tool.update(world, view, kWindow, mouse));
        tool.commit(world);
    }

    const std::vector<Sticker> last = world.stickers;
    tool.removeAll(world);
    tool.commit(world);
    tool.undo(world);
    CHECK(world.stickers == last);
    tool.redo(world);
    CHECK(world.stickers.empty() && !tool.canRedo());

    // A mere click on the sheet.
    const PassView view = viewOf(world, 2, 1.0f);
    tool.setCar(2);
    StickerTool::Mouse click;
    click.overUi = true;
    tool.takeFromSheet("heart");
    tool.update(world, view, kWindow, click);
    CHECK(world.stickers.size() == 1 && world.stickers[0].picture == "heart" && world.stickers[0].body == 2);
}

void testFile()
{
    const std::string path = (std::filesystem::temp_directory_path() / "seatrain_test_stickers.txt").string();
    std::vector<Sticker> all{placed(0, fromSide(1.0f, 5.0f, 1.0f), 2.0f), placed(stickers::kCaboose, fromSide(-1.0f, 4.6f, 0.0f), 1.0f)};
    all[1].picture = "my own picture.png";
    CHECK(stickers::save(all, path));
    const std::vector<Sticker> back = stickers::load(path);
    CHECK(back.size() == 2);
    for (size_t i = 0; i < 2; ++i) {
        CHECK(back[i].picture == all[i].picture && back[i].body == all[i].body);
        CHECK(glm::distance(back[i].position, all[i].position) < 1e-4f && glm::distance(back[i].up, all[i].up) < 1e-4f);
    }
    std::ofstream(path) << "nonsense\n0 1 2 3\n0 0 0 0 0 0 0 0 1 0 2 star\n0 nan 0 0 1 0 0 0 1 0 2 star\n1 0 3 0 1 0 0 0 1 0 900 star\n";
    const std::vector<Sticker> odd = stickers::load(path);
    CHECK(odd.size() == 1 && odd[0].size == Sticker::kLargest);
    std::filesystem::remove(path);
    CHECK(stickers::load(path).empty());
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    testArt();
    testBodies();
    testCutOut();
    testDragging();
    testFile();
    return 0;
}
