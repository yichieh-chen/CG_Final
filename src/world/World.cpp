#include "world/World.h"

#include "core/Assets.h"

World::World()
{
    // Low sun: long shadows and a glitter path towards the viewer.
    sunDirection = glm::normalize(glm::vec3(0.42f, 0.36f, 0.83f));

    IslandSite home;
    home.params.radius = 46.0f;
    home.params.height = 24.0f;
    home.params.seed = 3;
    home.params.plateau = 7.0f;
    home.lighthouseHeight = 34.0f;
    home.lighthouseRadius = 4.4f;
    home.lighthouseStripes = 7;
    home.palms = 26;
    home.rocks = 14;

    IslandSite hill; // the start track runs through it
    hill.position = {-112.0f, 0.0f, 32.0f};
    hill.params.radius = 34.0f;
    hill.params.height = 34.0f;
    hill.params.seed = 8;
    hill.palms = 16;
    hill.rocks = 10;

    IslandSite east;
    east.position = {165.0f, 0.0f, 70.0f};
    east.params.radius = 38.0f;
    east.params.height = 18.0f;
    east.params.seed = 12;
    east.palms = 22;
    east.rocks = 12;

    IslandSite north;
    north.position = {70.0f, 0.0f, -190.0f};
    north.params.radius = 44.0f;
    north.params.height = 38.0f;
    north.params.seed = 21;
    north.palms = 14;
    north.rocks = 16;

    IslandSite west;
    west.position = {-190.0f, 0.0f, -120.0f};
    west.params.radius = 30.0f;
    west.params.height = 14.0f;
    west.params.seed = 33;
    west.params.plateau = 5.0f;
    west.lighthouseHeight = 24.0f;
    west.lighthouseRadius = 2.3f;
    west.lighthouseStripes = 3;
    west.lighthousePaint = 0x2E6FA8;
    west.palms = 12;
    west.rocks = 8;

    sites = {home, hill, east, north, west};
    loadStartTrack();
}

void World::loadStartTrack()
{
    track.load(assetPath("tracks/archipelago.txt"));
    train.place(track, 0.0f);
}
