// The solids of the park touch exactly when their shapes do, and those of the train fit its models.
#include "check.h"
#include "core/Assets.h"
#include "park/Solid.h"
#include "park_clip.h"

using namespace park;

namespace {

void boxes()
{
    const Solid a{glm::mat4(1.0f), {1.0f, 1.0f, 1.0f}};
    const auto at = [](const glm::vec3& p, float turn = 0.0f) { return glm::rotate(glm::translate(glm::mat4(1.0f), p), turn, glm::vec3(0.0f, 0.0f, 1.0f)); };
    CHECK(touch(a, {at({1.9f, 0.0f, 0.0f}), glm::vec3(1.0f)}));
    CHECK(!touch(a, {at({2.1f, 0.0f, 0.0f}), glm::vec3(1.0f)}));
    CHECK(touch(a, {at({2.3f, 0.0f, 0.0f}, 0.7854f), glm::vec3(1.0f)})); // its corner reaches 1.41
    CHECK(!touch(a, {at({2.1f, 2.1f, 0.0f}, 0.7854f), glm::vec3(1.0f)}));
    CHECK(touch(a, glm::vec3(1.5f, 1.5f, 0.0f), 0.8f) && !touch(a, glm::vec3(1.5f, 1.5f, 0.0f), 0.6f));
    CHECK(std::abs(distance({-5.0f, 1.0f, 0.0f}, {5.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f}) - 1.0f) < 1e-5f);
}

void train()
{
    World world;
    world.train.setCarCount(2);
    for (const float lean : {0.0f, 0.56f, -0.56f}) {
        world.train.lean = lean;
        const std::vector<Solid> solids = trainSolids(world);
        const std::vector<parktest::Placed> meshes = parktest::trainMeshes(world);
        CHECK(solids.size() == meshes.size());
        for (size_t i = 0; i < solids.size(); ++i) {
            glm::vec3 low(1e9f), high(-1e9f); // of the model in the coordinates of the solid
            for (const Vertex& v : meshes[i].mesh->vertices) {
                const glm::vec3 p(glm::inverse(solids[i].at) * meshes[i].at * glm::vec4(v.position, 1.0f));
                low = glm::min(low, p);
                high = glm::max(high, p);
            }
            std::printf("car %d: %.2f %.2f %.2f .. %.2f %.2f %.2f of %.2f %.2f %.2f\n", static_cast<int>(i), low.x, low.y, low.z, high.x, high.y, high.z, solids[i].half.x, solids[i].half.y, solids[i].half.z);
            CHECK(glm::length(high - solids[i].half) < 2.0f && glm::length(-low - solids[i].half) < 2.0f);
        }
    }
}

void meshes()
{
    const MeshData box = models::box(glm::vec3(1.0f), glm::vec3(1.0f));
    const auto at = [](float x) { return glm::translate(glm::mat4(1.0f), glm::vec3(x, 0.1f, 0.05f)); };
    CHECK(parktest::clip({&box, glm::mat4(1.0f)}, {&box, at(2.05f)}).depth == 0.0f);
    const float depth = parktest::clip({&box, glm::mat4(1.0f)}, {&box, at(1.5f)}).depth;
    CHECK(depth > 0.3f && depth < 0.51f);
}

} // namespace

int main(int, char** argv)
{
    initAssets(argv[0]);
    boxes();
    train();
    meshes();
}
