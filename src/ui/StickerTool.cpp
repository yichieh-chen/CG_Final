#include "ui/StickerTool.h"

#include "render/StickerBook.h"
#include "ui/ComicStyle.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace {

constexpr float kNewSize = 2.0f;
constexpr size_t kMostStickers = 100; // each of them is a draw call in every pass
constexpr size_t kMostSteps = 200;

glm::vec3 rotated(const glm::vec3& v, const glm::vec3& axis, float radians)
{
    return glm::vec3(glm::rotate(glm::mat4(1.0f), radians, axis) * glm::vec4(v, 0.0f));
}

// Upright on the sides of a car. On its roof, the side of the picture that is up on the screen follows the edges of the car.
glm::vec3 naturalUp(const glm::vec3& normal, const glm::vec3& screenUp)
{
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    if (std::abs(normal.y) > 0.75f)
        up = std::abs(screenUp.x) > std::abs(screenUp.z) ? glm::vec3(std::copysign(1.0f, screenUp.x), 0.0f, 0.0f)
                                                         : glm::vec3(0.0f, 0.0f, std::copysign(1.0f, screenUp.z));
    return glm::normalize(up - glm::dot(up, normal) * normal);
}

glm::vec3 screenUpIn(const glm::mat4& pose, const PassView& view)
{
    return glm::transpose(glm::mat3(pose)) * glm::vec3(view.view[0][1], view.view[1][1], view.view[2][1]);
}

} // namespace

void StickerTool::start(const World& world)
{
    m_active = true;
    m_selected = -1;
    m_dragging = false;
    m_carried.clear();
    m_car = std::min(m_car, world.train.carCount() - 1);
    m_states = {world.stickers};
    m_current = 0;
}

void StickerTool::stop()
{
    m_active = m_dragging = false;
    m_selected = -1;
    m_carried.clear();
}

Sticker* StickerTool::current(World& world) const
{
    return m_selected >= 0 && m_selected < static_cast<int>(world.stickers.size()) ? &world.stickers[static_cast<size_t>(m_selected)] : nullptr;
}

std::optional<StickerTool::CarHit> StickerTool::carUnder(const World& world, const PassView& view, const glm::vec2& size, const glm::vec2& place)
{
    const Ray ray = screenRay(place, size, view.view, view.projection);
    std::optional<CarHit> best;
    const int cars = world.train.carCount();
    for (int car = 0; car < cars; ++car) {
        const TrainCarPose pose = world.train.carPose(world.track, car);
        if (!intersectSphere(ray, pose.center, Train::kCarLength)) // generous: also from inside
            continue;
        const glm::mat4 toCar = glm::inverse(pose.body); // rigid, so distances stay
        const Ray local{glm::vec3(toCar * glm::vec4(ray.origin, 1.0f)), glm::normalize(glm::vec3(toCar * glm::vec4(ray.direction, 0.0f)))};
        const std::optional<stickers::Hit> hit = stickers::hitSurface(stickers::carBody(stickers::bodyOfCar(car, cars)), local);
        if (hit && (!best || hit->distance < best->hit.distance))
            best = CarHit{car, pose.body, local, *hit};
    }
    return best;
}

int StickerTool::stickerAt(const World& world, const CarHit& at)
{
    const int body = stickers::bodyOfCar(at.car, world.train.carCount());
    for (int i = static_cast<int>(world.stickers.size()) - 1; i >= 0; --i) { // the last one lies on top
        const Sticker& s = world.stickers[static_cast<size_t>(i)];
        if (s.body == body && glm::dot(s.normal, at.hit.normal) > 0.1f && stickers::placeIn(s, at.hit.position))
            return i;
    }
    return -1;
}

bool StickerTool::move(World& world, const PassView& view, const glm::vec2& size, const glm::vec2& place)
{
    Sticker* s = current(world);
    const std::optional<CarHit> at = s ? carUnder(world, view, size, place) : std::nullopt;
    if (!at)
        return false; // beside the train it waits at its last place
    s->body = stickers::bodyOfCar(at->car, world.train.carCount());
    s->position = at->hit.position;
    s->normal = stickers::meanNormal(stickers::carBody(s->body), at->ray, at->hit, s->size);
    s->up = rotated(naturalUp(s->normal, screenUpIn(at->pose, view)), s->normal, m_turned);
    m_car = at->car;
    return true;
}

bool StickerTool::putAt(World& world, const PassView& view, const glm::vec2& size, const glm::vec2& place, const std::string& picture)
{
    if (world.stickers.size() >= kMostStickers || !carUnder(world, view, size, place))
        return false;
    Sticker s;
    s.picture = picture;
    s.size = kNewSize;
    world.stickers.push_back(s);
    m_selected = static_cast<int>(world.stickers.size()) - 1;
    m_turned = 0.0f;
    return move(world, view, size, place);
}

bool StickerTool::update(World& world, const PassView& view, const glm::vec2& size, const Mouse& mouse)
{
    if (!m_active)
        return false;
    if (!m_carried.empty()) {
        if (mouse.down) {
            if (!mouse.overUi && putAt(world, view, size, mouse.position, m_carried)) {
                m_carried.clear();
                m_dragging = true;
                m_grip = glm::vec2(0.0f);
            }
        } else {
            const std::string picture = std::exchange(m_carried, {});
            if (mouse.overUi) { // it was a click
                const glm::mat4 body = world.train.carPose(world.track, std::min(m_car, world.train.carCount() - 1)).body;
                for (const float height : {4.4f, 3.2f, 5.6f}) {
                    const std::optional<glm::vec2> place = toScreen(glm::vec3(body * glm::vec4(0.0f, height, 0.0f, 1.0f)), size, view.view, view.projection);
                    if (place && putAt(world, view, size, *place, picture))
                        break;
                }
            }
        }
    }

    if (mouse.pressed && !m_dragging) {
        const std::optional<CarHit> at = carUnder(world, view, size, mouse.position);
        m_selected = at ? stickerAt(world, *at) : -1;
        if (Sticker* s = current(world)) {
            m_dragging = true;
            m_car = at->car;
            const std::optional<glm::vec2> middle = toScreen(glm::vec3(at->pose * glm::vec4(s->position, 1.0f)), size, view.view, view.projection);
            m_grip = middle ? *middle - mouse.position : glm::vec2(0.0f);
            const glm::vec3 natural = naturalUp(s->normal, screenUpIn(at->pose, view));
            m_turned = std::atan2(glm::dot(glm::cross(natural, s->up), s->normal), glm::dot(natural, s->up));
        }
    } else if (m_dragging && mouse.down) {
        // Only a mouse that moves may move the sticker: a click selects it and leaves it as it is.
        if (mouse.position != m_last)
            move(world, view, size, mouse.position + m_grip);
    }
    m_last = mouse.position;
    if (!mouse.down)
        m_dragging = false;

    if (mouse.wheel == 0.0f || mouse.overUi)
        return false;
    Sticker* s = current(world);
    if (!s)
        return false;
    if (!m_dragging) {
        const std::optional<CarHit> at = carUnder(world, view, size, mouse.position);
        if (!at || stickerAt(world, *at) != m_selected)
            return false; // the wheel moves the camera
    }
    resize(world, s->size * std::pow(1.08f, mouse.wheel));
    return true;
}

void StickerTool::turn(World& world, float radians)
{
    if (Sticker* s = current(world)) {
        s->up = glm::normalize(rotated(s->up, s->normal, radians));
        m_turned += radians;
    }
}

void StickerTool::resize(World& world, float size)
{
    if (Sticker* s = current(world))
        s->size = std::clamp(size, Sticker::kSmallest, Sticker::kLargest);
}

void StickerTool::remove(World& world)
{
    if (current(world))
        world.stickers.erase(world.stickers.begin() + m_selected);
    m_selected = -1;
    m_dragging = false;
}

void StickerTool::removeAll(World& world)
{
    world.stickers.clear();
    m_selected = -1;
    m_dragging = false;
}

void StickerTool::commit(const World& world)
{
    if (!m_active || m_dragging || world.stickers == m_states[m_current])
        return;
    m_states.resize(m_current + 1);
    m_states.push_back(world.stickers);
    if (m_states.size() > kMostSteps)
        m_states.erase(m_states.begin());
    m_current = m_states.size() - 1;
}

void StickerTool::restore(World& world, size_t state, bool possible)
{
    if (!possible)
        return;
    m_current = state;
    world.stickers = m_states[state];
    m_selected = -1;
    m_dragging = false;
}

void StickerTool::draw(const World& world, const PassView& view, const glm::vec2& size) const
{
    if (!m_active || m_selected < 0 || m_selected >= static_cast<int>(world.stickers.size()))
        return;
    const Sticker& s = world.stickers[static_cast<size_t>(m_selected)];
    const std::optional<int> car = stickers::carOfBody(s.body, world.train.carCount());
    if (!car)
        return;
    const glm::mat4 body = world.train.carPose(world.track, *car).body;
    const glm::vec3 toEye = view.eye - glm::vec3(body * glm::vec4(s.position, 1.0f));
    if (glm::dot(glm::vec3(body * glm::vec4(s.normal, 0.0f)), toEye) < 0.0f)
        return; // on the far side of the car
    const float half = 0.54f * s.size;
    std::array<ImVec2, 4> corners;
    for (size_t i = 0; i < corners.size(); ++i) {
        const float x = i == 0 || i == 3 ? -half : half, y = i < 2 ? -half : half;
        const glm::vec3 corner(body * glm::vec4(s.position + x * s.right() + y * s.up, 1.0f));
        const std::optional<glm::vec2> at = toScreen(corner, size, view.view, view.projection);
        if (!at)
            return;
        corners[i] = ImVec2(at->x, at->y);
    }
    ImDrawList* list = ImGui::GetBackgroundDrawList();
    const float scale = size.y / 720.0f;
    list->AddPolyline(corners.data(), 4, IM_COL32(27, 18, 48, 255), 5.0f * scale, ImDrawFlags_Closed);
    list->AddPolyline(corners.data(), 4, IM_COL32(255, 197, 49, 255), 2.0f * scale, ImDrawFlags_Closed);
    for (const ImVec2& corner : corners) {
        list->AddCircleFilled(corner, 5.0f * scale, IM_COL32(27, 18, 48, 255));
        list->AddCircleFilled(corner, 3.0f * scale, IM_COL32(255, 197, 49, 255));
    }
}

StickerTool::Request StickerTool::drawPanel(World& world, StickerBook& book, float width, float scale)
{
    Request request;
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(width * scale, std::min(ImGui::GetIO().DisplaySize.y - 24.0f, 620.0f * scale)), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Decorate the train")) {
        const int cars = world.train.carCount();
        m_car = std::min(m_car, cars - 1);
        if (ImGui::Button("<"))
            request.lookAt = (m_car + cars - 1) % cars;
        ImGui::SameLine();
        if (ImGui::Button(">"))
            request.lookAt = (m_car + 1) % cars;
        ImGui::SameLine();
        if (m_car == 0)
            ImGui::TextUnformatted("Locomotive");
        else if (m_car == cars - 1)
            ImGui::TextUnformatted("Caboose");
        else
            ImGui::Text("Passenger car %d", m_car);
        if (ImGui::Button("Other side"))
            request.otherSide = true;

        ImGui::SeparatorText("Stickers");
        ImGui::TextWrapped("Drag one onto the train.");
        const std::vector<std::string>& names = book.names();
        constexpr int kColumns = 4;
        const ImGuiStyle& style = ImGui::GetStyle();
        const float cell = std::max((ImGui::GetContentRegionAvail().x - (kColumns - 1) * style.ItemSpacing.x) / kColumns - 2.0f * style.FramePadding.x, 16.0f);
        for (size_t i = 0; i < names.size(); ++i) {
            if (i % kColumns)
                ImGui::SameLine();
            ImGui::PushID(static_cast<int>(i));
            ImGui::ImageButton("sticker", static_cast<ImTextureID>(book.find(names[i])->id()), ImVec2(cell, cell), ImVec2(0, 1), ImVec2(1, 0)); // the lowest row comes first
            if (ImGui::IsItemActivated())
                takeFromSheet(names[i]);
            ImGui::SetItemTooltip("%s", names[i].c_str());
            ImGui::PopID();
        }
        ImGui::TextWrapped("Your own: drop a PNG or JPG file on this window.");
        if (!book.message().empty())
            ImGui::TextWrapped("%s", book.message().c_str());

        ImGui::SeparatorText("Selected sticker");
        Sticker* s = current(world);
        ImGui::BeginDisabled(!s);
        float side = s ? s->size : kNewSize;
        if (ImGui::SliderFloat("Size", &side, Sticker::kSmallest, Sticker::kLargest, "%.1f", ImGuiSliderFlags_AlwaysClamp))
            resize(world, side);
        ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
        if (ImGui::Button("Turn left (Q)"))
            turn(world, glm::radians(5.0f));
        ImGui::SameLine();
        if (ImGui::Button("Turn right (E)"))
            turn(world, glm::radians(-5.0f));
        ImGui::PopItemFlag();
        if (ImGui::Button("Remove (Del)"))
            remove(world);
        ImGui::EndDisabled();
        ImGui::TextDisabled("The wheel over it changes its size");

        ImGui::Separator();
        ImGui::BeginDisabled(!canUndo());
        if (ImGui::Button("Undo"))
            undo(world);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!canRedo());
        if (ImGui::Button("Redo"))
            redo(world);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(world.stickers.empty());
        if (ImGui::Button("Remove all"))
            removeAll(world);
        ImGui::EndDisabled();
        if (goldButton("Done (C)"))
            request.close = true;
    }
    ImGui::End();
    return request;
}
