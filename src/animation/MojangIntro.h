#pragma once

#include <algorithm>

namespace animated_mojang {

// Port of the original MojangAnimation: Mojang logo frames, STUDIOS fade-in and the startup sound.
// It plays once the game has finished loading. Afterwards the overlay stays up over the start of the menu
// opening, in place of the loading picture, and the caller fades it out on that picture's schedule.
struct IntroTiming {
    static constexpr int    frameCount      = 79;
    static constexpr double frameMs         = 40;
    static constexpr double logoFadeMs      = 300;
    static constexpr double studiosStartMs  = frameCount * frameMs;
    static constexpr double studiosFadeMs   = 400;
    static constexpr double soundDelayMs    = 350;
    static constexpr double soundRetryMs    = 200;
    static constexpr double soundLengthMs   = 4066;
    static constexpr double soundTailMs     = 450;
    static constexpr double soundFallbackMs = 8000;
    static constexpr double maxVisualStepMs = 50;
    static constexpr double leadInMs        = 500; // Dark overlay fades in over the loading picture first.
    static constexpr double studiosEndMs    = studiosStartMs + studiosFadeMs;
    static constexpr double totalMs         = std::max(soundDelayMs + soundLengthMs + soundTailMs, studiosEndMs);
};

struct IntroFrame {
    bool  active       = false; // Overlay is drawn.
    bool  released     = false; // Animation finished: the menu opening may start under the overlay.
    bool  requestSound = false; // Try to start the startup sound now and report it with soundResult().
    int   logoFrame    = 0;
    float logoAlpha = 0, studiosAlpha = 0, overlayAlpha = 0;
};

class MojangIntro {
public:
    // soundDelayMs: logo time at which the sound starts (the logo holds there until it plays).
    // releaseMs: logo time at which the menu opening starts; never before the finished STUDIOS frame.
    // fadeIn: fade the dark overlay in over the loading picture first, instead of cutting to it.
    explicit MojangIntro(
        bool   withSound    = true,
        double soundDelayMs = IntroTiming::soundDelayMs,
        double releaseMs    = IntroTiming::totalMs,
        bool   fadeIn       = true
    )
    : mWithSound(withSound),
      mSoundDelay(std::max(0.0, soundDelayMs)),
      mRelease(std::max(releaseMs, IntroTiming::studiosEndMs)),
      mLeadIn(fadeIn ? IntroTiming::leadInMs : 0) {}

    void start(double nowMs) {
        if (mState != State::Idle) return;
        mState     = State::LeadIn;
        mStartedAt = nowMs;
    }

    IntroFrame update(double nowMs) {
        IntroFrame frame;
        if (mState == State::Idle) return frame;
        if (mState == State::Done) {
            frame.released = true;
            return frame;
        }
        if (mState == State::LeadIn) {
            frame.active       = true;
            frame.overlayAlpha = mLeadIn > 0 ? unit((nowMs - mStartedAt) / mLeadIn) : 1;
            if (frame.overlayAlpha < 1) return frame;
            mState = State::Playing; // The logo clock starts on the following update.
            return frame;
        }
        if (mState == State::Playing) {
            // Like the original, advance by wall time with a bounded step after a hitch; the first update only
            // records the time.
            if (mLastUpdate >= 0) mVisual += std::clamp(nowMs - mLastUpdate, 0.0, IntroTiming::maxVisualStepMs);
            mLastUpdate = nowMs;
            if (mWithSound && !mSoundReleased && mVisual >= mSoundDelay) {
                // Hold the visuals at the sound's start point until it plays.
                mVisual = mSoundDelay;
                if (mLastAttempt < 0 || nowMs - mLastAttempt >= IntroTiming::soundRetryMs) {
                    mLastAttempt       = nowMs;
                    frame.requestSound = true;
                }
            }
            if (mVisual >= mRelease) mState = State::Released;
        }
        frame.active    = true;
        frame.logoFrame = std::min(static_cast<int>(mVisual / IntroTiming::frameMs), IntroTiming::frameCount - 1);
        frame.logoAlpha = unit(mVisual / IntroTiming::logoFadeMs);
        frame.studiosAlpha = unit((mVisual - IntroTiming::studiosStartMs) / IntroTiming::studiosFadeMs);
        frame.overlayAlpha = 1;
        frame.released     = mState == State::Released;
        return frame;
    }

    void soundResult(double nowMs, bool started) {
        if (mSoundReleased) return;
        if (started) {
            mSoundReleased = mSoundStarted = true;
            mVisual                        = mSoundDelay;
        } else if (nowMs - mStartedAt >= IntroTiming::soundFallbackMs) {
            mSoundReleased = true; // Continue silently rather than holding the logo forever.
        }
    }

    void skip() {
        if (mState == State::Idle) mStartedAt = 0;
        mState = State::Done;
    }
    bool started() const { return mState != State::Idle; }
    bool soundStarted() const { return mSoundStarted; }
    double startedAt() const { return mStartedAt; }

private:
    enum class State { Idle, LeadIn, Playing, Released, Done };
    static float unit(double value) { return static_cast<float>(std::clamp(value, 0.0, 1.0)); }

    bool   mWithSound;
    double mSoundDelay, mRelease, mLeadIn;
    State  mState     = State::Idle;
    double mStartedAt = 0, mLastUpdate = -1, mVisual = 0, mLastAttempt = -1;
    bool   mSoundReleased = false, mSoundStarted = false;
};

struct IntroPlacement {
    float logoX, logoY, logoWidth, logoHeight, studiosX, studiosY, studiosWidth, studiosHeight;
};
// The original's layout in GUI units: logo 4x the vanilla logo height, nudged up; STUDIOS centered below it.
inline IntroPlacement introPlacement(float width, float height) {
    const float vanillaHeight = std::min(width * 0.75f, height) * 0.25f;
    IntroPlacement p{};
    p.logoWidth     = vanillaHeight * 4;
    p.logoHeight    = p.logoWidth * 83 / 540;
    p.logoX         = (width - p.logoWidth) / 2;
    p.logoY         = (height - p.logoHeight) / 2 - vanillaHeight * 0.16f;
    p.studiosHeight = vanillaHeight * 0.2f;
    p.studiosWidth  = p.studiosHeight * 506 / 56;
    p.studiosX      = (width - p.studiosWidth) / 2;
    p.studiosY      = p.logoY + p.logoHeight + vanillaHeight * 0.12f;
    return p;
}

// Region inside a baked page, in pixels and in normalized UVs.
struct IntroAtlasRegion {
    int   page;
    float u, v, width, height;
};
// The Windows build stores the 79 logo frames in a 6000x1032 atlas. That does not fit every phone GPU, so
// tools/bake_mojang_intro.py repacks the cropped 540x83 frames into pages of COLS x ROWS_PER_PAGE slots, each slot
// padded by a transparent gutter so bilinear filtering never bleeds. Keep these numbers in sync with that script.
struct IntroAtlas {
    static constexpr int logoWidth = 540, logoHeight = 83, gutter = 2, columns = 3, rowsPerPage = 23;
    static constexpr int slotWidth = logoWidth + 2 * gutter, slotHeight = logoHeight + 2 * gutter;
    static constexpr int framesPerPage = columns * rowsPerPage;
    static constexpr int pageCount     = (IntroTiming::frameCount + framesPerPage - 1) / framesPerPage;
    static constexpr int pageWidth     = columns * slotWidth;
    static constexpr int pageHeight(int page) {
        const int frames = std::min(framesPerPage, IntroTiming::frameCount - page * framesPerPage);
        return (frames + columns - 1) / columns * slotHeight;
    }
};
inline IntroAtlasRegion introLogoRegion(int frame) {
    frame = std::clamp(frame, 0, IntroTiming::frameCount - 1);
    const int page = frame / IntroAtlas::framesPerPage, local = frame % IntroAtlas::framesPerPage;
    const float x = static_cast<float>(local % IntroAtlas::columns * IntroAtlas::slotWidth + IntroAtlas::gutter);
    const float y = static_cast<float>(local / IntroAtlas::columns * IntroAtlas::slotHeight + IntroAtlas::gutter);
    return {page, x / IntroAtlas::pageWidth, y / IntroAtlas::pageHeight(page),
            static_cast<float>(IntroAtlas::logoWidth) / IntroAtlas::pageWidth,
            static_cast<float>(IntroAtlas::logoHeight) / IntroAtlas::pageHeight(page)};
}
// The baked studios.png is already cropped to the 506x56 STUDIOS text.
inline IntroAtlasRegion introStudiosRegion() { return {0, 0, 0, 1, 1}; }
} // namespace animated_mojang
