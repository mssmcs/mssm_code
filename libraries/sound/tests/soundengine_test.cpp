// These tests mix the sound themselves instead of using the speakers, so they don't need
// a sound card and can check the actual samples.

#include "graphicsbase.h"
#include "soundengine.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr int soundFrames = 4800; // a tenth of a second
constexpr double level = 0.5;

void write(std::ofstream &out, uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; i++) {
        out.put(static_cast<char>(value >> (8 * i)));
    }
}

// Every sample has the same value, so the loudest mixed sample shows the volume
void writeWav(const std::string &filename)
{
    std::ofstream out(filename, std::ios::binary);
    const uint32_t dataBytes = soundFrames * 2;
    out << "RIFF";
    write(out, 36 + dataBytes, 4);
    out << "WAVEfmt ";
    write(out, 16, 4);
    write(out, 1, 2); // PCM
    write(out, 1, 2); // mono
    write(out, SoundEngine::mixSampleRate, 4);
    write(out, SoundEngine::mixSampleRate * 2, 4);
    write(out, 2, 2);
    write(out, 16, 2);
    out << "data";
    write(out, dataBytes, 4);
    for (int i = 0; i < soundFrames; i++) {
        write(out, static_cast<uint32_t>(level * 32768), 2);
    }
}

class SoundTest : public testing::Test
{
protected:
    std::string filename = (std::filesystem::temp_directory_path()
        / (std::string("mssm_") + testing::UnitTest::GetInstance()->current_test_info()->name() + ".wav")).string();

    void SetUp() override { writeWav(filename); }
    void TearDown() override { std::filesystem::remove(filename); }

    static double loudest(SoundEngine &engine, int frames = 480)
    {
        double result = 0;
        for (float sample : engine.mix(frames)) {
            result = std::max(result, std::abs(static_cast<double>(sample)));
        }
        return result;
    }
};

TEST_F(SoundTest, PlaysAtTheGivenVolume)
{
    SoundEngine engine{SoundEngine::Output::none};
    SoundHandle sound = engine.create(filename);
    EXPECT_NEAR(loudest(engine), 0, 0.001);
    sound.play(0.5);
    EXPECT_NEAR(loudest(engine), level * 0.5, 0.001);
}

TEST_F(SoundTest, VolumeIsNotKeptForTheNextPlay)
{
    SoundEngine engine{SoundEngine::Output::none};
    SoundHandle sound = engine.create(filename);
    sound.play(0.2);
    engine.mix(soundFrames * 2);
    sound.play();
    EXPECT_NEAR(loudest(engine), level, 0.001);
}

TEST_F(SoundTest, EndsAndCanPlayAgain)
{
    SoundEngine engine{SoundEngine::Output::none};
    SoundHandle sound = engine.create(filename);
    for (int i = 0; i < 3; i++) {
        sound.play();
        EXPECT_TRUE(sound.isPlaying());
        EXPECT_NEAR(loudest(engine), level, 0.001);
        engine.mix(soundFrames * 2);
        EXPECT_FALSE(sound.isPlaying());
        EXPECT_NEAR(loudest(engine), 0, 0.001);
    }
}

TEST_F(SoundTest, OverlappingPlaysAddUp)
{
    SoundEngine engine{SoundEngine::Output::none};
    SoundHandle sound = engine.create(filename);
    sound.play(0.2);
    engine.mix(480);
    sound.play(0.4);
    EXPECT_NEAR(loudest(engine), level * 0.6, 0.001);
}

TEST_F(SoundTest, LoopsUntilStopped)
{
    SoundEngine engine{SoundEngine::Output::none};
    SoundHandle sound = engine.create(filename);
    sound.play(1, true);
    engine.mix(soundFrames * 10);
    EXPECT_TRUE(sound.isPlaying());
    EXPECT_NEAR(loudest(engine), level, 0.001);
    sound.stop();
    EXPECT_FALSE(sound.isPlaying());
    EXPECT_NEAR(loudest(engine), 0, 0.001);
}

TEST_F(SoundTest, ChangesTheVolumeWhilePlaying)
{
    SoundEngine engine{SoundEngine::Output::none};
    SoundHandle sound = engine.create(filename);
    sound.play();
    engine.mix(480);
    sound.setVolume(0.1);
    EXPECT_NEAR(loudest(engine), level * 0.1, 0.001);
}

TEST_F(SoundTest, KeepsPlayingAfterTheHandleIsGone)
{
    SoundEngine engine{SoundEngine::Output::none};
    engine.create(filename).play();
    engine.create(filename); // creating a sound cleans up finished ones
    EXPECT_NEAR(loudest(engine), level, 0.001);
}

TEST_F(SoundTest, MissingFileAndEmptyHandleDoNothing)
{
    SoundEngine engine{SoundEngine::Output::none};
    for (SoundHandle sound : {engine.create("no such file.wav"), SoundHandle{}}) {
        sound.play();
        sound.setVolume(1);
        EXPECT_FALSE(sound.isPlaying());
        sound.stop();
    }
}

TEST_F(SoundTest, HandleCanOutliveTheEngine)
{
    SoundHandle sound;
    {
        SoundEngine engine{SoundEngine::Output::none};
        sound = engine.create(filename);
        sound.play();
    }
    sound.play();
    EXPECT_FALSE(sound.isPlaying());
}

// What a program calls on its Graphics object
class MusicTest : public SoundTest
{
protected:
    class Host : public mssm::SoundHost
    {
    public:
        Host() : SoundHost{SoundEngine::Output::none} {}
        using SoundHost::getSoundPlayer;
    };

    Host g;

    double loudest() { return SoundTest::loudest(g.getSoundPlayer()); }
};

TEST_F(MusicTest, PlaysSoundsAtTheGivenVolume)
{
    mssm::Sound sound(g, filename);
    g.play(sound, 0.4);
    EXPECT_NEAR(loudest(), level * 0.4, 0.001);
}

TEST_F(MusicTest, RepeatsUntilStopped)
{
    g.music(filename);
    g.getSoundPlayer().mix(soundFrames * 10);
    EXPECT_NEAR(loudest(), level, 0.001);
    g.stopMusic();
    EXPECT_NEAR(loudest(), 0, 0.001);
}

TEST_F(MusicTest, KnowsWhetherItIsPlaying)
{
    EXPECT_FALSE(g.isMusicPlaying());
    g.music(filename);
    g.getSoundPlayer().mix(soundFrames * 10);
    EXPECT_TRUE(g.isMusicPlaying());
    g.stopMusic();
    EXPECT_FALSE(g.isMusicPlaying());

    g.music(filename, 1, false);
    EXPECT_TRUE(g.isMusicPlaying());
    g.getSoundPlayer().mix(soundFrames * 2);
    EXPECT_FALSE(g.isMusicPlaying());

    mssm::Sound sound(g, filename);
    g.play(sound); // isn't music
    EXPECT_FALSE(g.isMusicPlaying());
}

TEST_F(MusicTest, CanPlayOnce)
{
    g.music(filename, 1, false);
    EXPECT_NEAR(loudest(), level, 0.001);
    g.getSoundPlayer().mix(soundFrames * 2);
    EXPECT_NEAR(loudest(), 0, 0.001);
}

TEST_F(MusicTest, NewMusicReplacesTheOld)
{
    g.music(filename);
    g.music(filename);
    EXPECT_NEAR(loudest(), level, 0.001);
}

TEST_F(MusicTest, KeepsTheMusicVolumeForTheNextMusic)
{
    g.setMusicVolume(0.3);
    g.music(filename);
    EXPECT_NEAR(loudest(), level * 0.3, 0.001);
    g.setMusicVolume(0.6);
    EXPECT_NEAR(loudest(), level * 0.6, 0.001);
    g.music(filename);
    EXPECT_NEAR(loudest(), level * 0.6, 0.001);
    g.music(filename, 0.2);
    EXPECT_NEAR(loudest(), level * 0.2, 0.001);
}

} // namespace
