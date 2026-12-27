#include "park/Attraction.h"

namespace park {

namespace {

class Dragon final : public Attraction {
public:
    RideId id() const override { return RideId::Dragon; }
    const char* name() const override { return "THE DRAGON"; }
    const char* verb() const override { return "EVERYTHING AT ONCE"; }
    ImU32 color() const override { return hud::kRed; }
    std::array<Round, 3> rounds() const override { return {{{"ONE", "..."}, {"TWO", "..."}, {"THREE", "..."}}}; }
    void begin(Stage&, int) override { m_age = 0.0f; }
    void update(Stage&, const Input&, float dt) override { m_age += dt; }
    bool over() const override { return m_age > 3.0f; }
    float quality() const override { return 1.0f; }
    Shot shot(const Stage& stage) const override { return {stage.at({0.0f, 24.0f, 70.0f}), stage.at({0.0f, 12.0f, 0.0f})}; }
    void addBuilding(World& world, const Stage& stage, float) const override
    {
        static const auto mesh = std::make_shared<const MeshData>(models::cylinder(14.0f, 10.0f, 20.0f, 12, {0.8f, 0.3f, 0.2f}));
        world.props.push_back(meshProp(mesh, stage.pad));
    }
    Input autoplay(const Stage&, const PassView&) override { return {}; }

private:
    float m_age = 0.0f;
};

} // namespace

std::unique_ptr<Attraction> makeDragon(std::function<bool(RideId)>) { return std::make_unique<Dragon>(); }

} // namespace park
