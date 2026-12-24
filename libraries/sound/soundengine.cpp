#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "soundengine.h"

#include <algorithm>
#include <iostream>

using namespace std;

SoundHandle::SoundHandle(std::shared_ptr<SoundEngine::Sound> sound)
    : sound{std::move(sound)}
{}

void SoundHandle::play(double volume, bool loop)
{
    if (sound && sound->engine) {
        sound->engine->play(sound, volume, loop);
    }
}

void SoundHandle::stop()
{
    if (sound) {
        sound->stop();
    }
}

void SoundHandle::setVolume(double volume)
{
    if (sound) {
        sound->setVolume(volume);
    }
}

bool SoundHandle::isPlaying() const
{
    return sound && sound->isPlaying();
}

SoundEngine::SoundInstance::SoundInstance()
    : ms{std::make_unique<ma_sound>()}
{}

SoundEngine::SoundInstance::~SoundInstance()
{
    if (loaded) {
        ma_sound_uninit(ms.get());
    }
}

unique_ptr<SoundEngine::SoundInstance> SoundEngine::SoundInstance::load(ma_engine *engine, const string &filename)
{
    unique_ptr<SoundInstance> instance{new SoundInstance};
    ma_result result = ma_sound_init_from_file(engine, filename.c_str(), 0, nullptr, nullptr, instance->ms.get());
    if (result != MA_SUCCESS) {
        cerr << "Can't load sound " << filename << ": " << ma_result_description(result) << endl;
        return nullptr;
    }
    instance->loaded = true;
    return instance;
}

unique_ptr<SoundEngine::SoundInstance> SoundEngine::SoundInstance::copy(ma_engine *engine, const SoundInstance &original)
{
    unique_ptr<SoundInstance> instance{new SoundInstance};
    ma_result result = ma_sound_init_copy(engine, original.ms.get(), 0, nullptr, instance->ms.get());
    if (result != MA_SUCCESS) {
        cerr << "Can't copy sound: " << ma_result_description(result) << endl;
        return nullptr;
    }
    instance->loaded = true;
    return instance;
}

void SoundEngine::SoundInstance::play(double volume, bool loop)
{
    setVolume(volume);
    ma_sound_set_looping(ms.get(), loop);
    ma_sound_seek_to_pcm_frame(ms.get(), 0);
    ma_result result = ma_sound_start(ms.get());
    if (result != MA_SUCCESS) {
        cerr << "Can't play sound: " << ma_result_description(result) << endl;
    }
}

void SoundEngine::SoundInstance::stop()
{
    ma_sound_stop(ms.get());
}

void SoundEngine::SoundInstance::setVolume(double volume)
{
    ma_sound_set_volume(ms.get(), static_cast<float>(std::clamp(volume, 0.0, 1.0)));
}

bool SoundEngine::SoundInstance::isPlaying() const
{
    return ma_sound_is_playing(ms.get()) && !ma_sound_at_end(ms.get());
}

bool SoundEngine::SoundInstance::isReusable() const
{
    // The mixer stops a finished sound a moment after it reaches the end
    return !ma_sound_is_playing(ms.get());
}

SoundEngine::Sound::Sound(SoundEngine &engine, const string &filename)
    : engine{&engine}
{
    if (engine.engine) {
        if (auto instance = SoundInstance::load(engine.engine.get(), filename)) {
            instances.push_back(std::move(instance));
        }
    }
}

void SoundEngine::Sound::play(double volume, bool loop)
{
    if (SoundInstance *instance = getPlayableSound()) {
        instance->play(volume, loop);
    }
}

void SoundEngine::Sound::stop()
{
    for (auto &instance : instances) {
        instance->stop();
    }
}

void SoundEngine::Sound::setVolume(double volume)
{
    for (auto &instance : instances) {
        instance->setVolume(volume);
    }
}

bool SoundEngine::Sound::isPlaying() const
{
    return std::any_of(instances.begin(), instances.end(), [](auto &instance) { return instance->isPlaying(); });
}

void SoundEngine::Sound::disconnect()
{
    instances.clear();
    engine = nullptr;
}

SoundEngine::SoundInstance *SoundEngine::Sound::getPlayableSound()
{
    if (instances.empty()) {
        return nullptr; // it couldn't be loaded
    }
    for (auto &instance : instances) {
        if (instance->isReusable()) {
            return instance.get();
        }
    }
    auto instance = SoundInstance::copy(engine->engine.get(), *instances.front());
    if (!instance) {
        return nullptr;
    }
    instances.push_back(std::move(instance));
    return instances.back().get();
}

SoundEngine::SoundEngine(Output output)
    : engine{std::make_unique<ma_engine>()} // this allows the header to only contain pointers,
                                            // so no need to include miniaudio.h there
{
    ma_engine_config engineConfig = ma_engine_config_init();
    if (output == Output::none) {
        engineConfig.noDevice = MA_TRUE;
        engineConfig.channels = mixChannels;
        engineConfig.sampleRate = mixSampleRate;
    }

    ma_result result = ma_engine_init(&engineConfig, engine.get());
    if (result != MA_SUCCESS) {
        cerr << "Can't start sound: " << ma_result_description(result) << endl;
        engine.reset();
    }
}

SoundEngine::~SoundEngine()
{
    // A program can still hold sounds after the engine is gone
    for (auto &weak : allSounds) {
        if (auto sound = weak.lock()) {
            sound->disconnect();
        }
    }
    playing.clear();

    if (engine) {
        ma_engine_uninit(engine.get());
    }
}

SoundHandle SoundEngine::create(const string &filename)
{
    cleanup();

    auto sound = std::make_shared<Sound>(*this, filename);
    allSounds.push_back(sound);
    return SoundHandle{sound};
}

vector<float> SoundEngine::mix(int frameCount)
{
    vector<float> samples(static_cast<size_t>(frameCount) * mixChannels);
    if (engine) {
        ma_engine_read_pcm_frames(engine.get(), samples.data(), frameCount, nullptr);
    }
    return samples;
}

void SoundEngine::cleanup()
{
    std::erase_if(playing, [](auto &sound) { return !sound->isPlaying(); });
    std::erase_if(allSounds, [](auto &sound) { return sound.expired(); });
}

void SoundEngine::play(const shared_ptr<Sound> &sound, double volume, bool loop)
{
    cleanup();

    sound->play(volume, loop);

    if (std::find(playing.begin(), playing.end(), sound) == playing.end()) {
        playing.push_back(sound);
    }
}
