#ifndef SOUNDENGINE_H
#define SOUNDENGINE_H

//#include "miniaudio.h"
#include <memory>
#include <string>
#include <vector>

class SoundHandle;

struct ma_sound;
struct ma_engine;

// Call everything here from one thread. The mixing happens on miniaudio's own thread.
class SoundEngine
{
    class SoundInstance // a SoundInstance is needed for each concurrently playing instance of a Sound
    {
    public:
        // Both give a null pointer if the sound can't be loaded or copied
        static std::unique_ptr<SoundInstance> load(ma_engine *engine, const std::string &filename);
        static std::unique_ptr<SoundInstance> copy(ma_engine *engine, const SoundInstance &original);
       ~SoundInstance();
        void play(double volume, bool loop);
        void stop();
        void setVolume(double volume);
        bool isPlaying() const;
        bool isReusable() const; // the mixer has finished with it
    private:
        SoundInstance();
        std::unique_ptr<ma_sound> ms;
        bool loaded{false};
    };

    class Sound
    {
    private:
        SoundEngine *engine; // null once the engine is gone
        // cache of instances to handle multiple simultaneous copies of a sound
        std::vector<std::unique_ptr<SoundInstance>> instances;
    public:
        Sound(SoundEngine &engine, const std::string &filename);

    private:
        void play(double volume, bool loop);
        void stop();
        void setVolume(double volume);
        bool isPlaying() const;
        void disconnect();
        SoundInstance *getPlayableSound();
        friend class SoundEngine;
        friend class SoundHandle;
    };

    std::unique_ptr<ma_engine> engine; // null if sound couldn't be started
    std::vector<std::weak_ptr<Sound>> allSounds;
    std::vector<std::shared_ptr<Sound>> playing; // keeps a sound alive until it has finished

public:
    enum class Output {
        speakers,
        none // nothing is heard. Call mix() to get the samples (for tests)
    };

    static constexpr int mixChannels = 2;
    static constexpr int mixSampleRate = 48000;

    explicit SoundEngine(Output output = Output::speakers);
   ~SoundEngine();
    SoundEngine(const SoundEngine &) = delete;
    SoundEngine &operator=(const SoundEngine &) = delete;

    SoundHandle create(const std::string &filename);

    // Only for Output::none: the next samples, with the channels interleaved
    std::vector<float> mix(int frameCount);

private:
    void cleanup();
    void play(const std::shared_ptr<Sound> &sound, double volume, bool loop);

    friend class SoundHandle;
};

// Does nothing if the sound couldn't be loaded.
class SoundHandle
{
    std::shared_ptr<SoundEngine::Sound> sound;

public:
    SoundHandle() {}
    SoundHandle(std::shared_ptr<SoundEngine::Sound> sound);
    void play(double volume = 1, bool loop = false); // volume 0 to 1
    void stop();
    void setVolume(double volume); // changes what is playing now
    explicit operator bool() const { return sound != nullptr; }
    bool isPlaying() const;
};


#endif // SOUNDENGINE_H
