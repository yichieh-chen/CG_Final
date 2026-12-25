#include "app/Audio.h"

struct Audio::Impl {};

Audio::Audio() = default;
Audio::~Audio() = default;
void Audio::setListener(const glm::vec3&, const glm::vec3&, const glm::vec3&) {}
void Audio::play(Sound, float) {}
void Audio::playAt(Sound, const glm::vec3&, float) {}
void Audio::setTrain(const glm::vec3&, float) {}
void Audio::setSea(float) {}
void Audio::setMusic(Music) {}
