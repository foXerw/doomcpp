#include "platform/pcm_voice.h"
#include "doctest.h"
#include "play/sfx.h"
#include "core/i_system.h"
#include <cstring>

namespace {
int g_lastId = -1;
int g_lastVol = -1;
int g_calls = 0;
void capture(int id, int vol) { g_lastId = id; g_lastVol = vol; ++g_calls; }
}  // namespace

TEST_CASE("I_StartSound routes through the platform hook (and survives no hook)") {
    g_calls = 0;
    I_SetSoundHook(nullptr);
    I_StartSound(SFX_PISTOL, 100);      // no hook: no-op, no crash
    CHECK(g_calls == 0);

    I_SetSoundHook(&capture);
    I_StartSound(SFX_DOROPN, 90);
    CHECK(g_calls == 1);
    CHECK(g_lastId == SFX_DOROPN);
    CHECK(g_lastVol == 90);
    I_SetSoundHook(nullptr);
}

TEST_CASE("sfxNames maps every sound id to a Freedoom DS lump name") {
    CHECK(sfxNames[SFX_NONE] == nullptr);
    CHECK(std::strcmp(sfxNames[SFX_PISTOL], "PISTOL") == 0);
    CHECK(std::strcmp(sfxNames[SFX_DOROPN], "DOROPN") == 0);
    CHECK(std::strcmp(sfxNames[SFX_BAREXP], "BAREXP") == 0);
    CHECK(std::strcmp(sfxNames[SFX_SPIDTH], "SPIDTH") == 0);
    for (int i = 1; i < NUMSFX; ++i) CHECK(sfxNames[i] != nullptr);
}

TEST_CASE("Long PCM effects play once across the old 32768 sample boundary") {
    for (std::size_t length : {32767u, 32768u, 32769u, 87094u, 103680u}) {
        CAPTURE(length);
        std::vector<std::int16_t> source(length);
        for (std::size_t i = 0; i < length; ++i)
            source[i] = static_cast<std::int16_t>(int(i % 61001) - 30500);
        for (std::size_t block : {257u, 1024u}) {
            audio::PcmVoice channel;
            channel.start(source, 127);
            std::vector<std::int16_t> result(length + 3 * block);
            for (std::size_t i = 0; i < result.size(); i += block) {
                channel.mix(result.data() + i, std::min(block, result.size() - i));
                REQUIRE(channel.active() == (i + block < length));
            }
            CHECK(std::equal(source.begin(), source.end(), result.begin()));
            CHECK(std::all_of(result.begin() + length, result.end(),
                              [](std::int16_t s) { return s == 0; }));
        }
    }
}

TEST_CASE("Replacing an active sound resets its position and preserves other voices") {
    const std::vector<std::int16_t> first{100,200,300}, second{32000,-32000};
    audio::PcmVoice channel;
    std::int16_t output[]{0,2000,-2000,42};
    channel.start(first, 127);
    channel.mix(output, 1);
    channel.start(second, 127);
    channel.mix(output+1, 3);
    CHECK(output[0] == 100);
    CHECK(output[1] == 32767);
    CHECK(output[2] == -32768);
    CHECK(output[3] == 42);
    CHECK_FALSE(channel.active());
}
