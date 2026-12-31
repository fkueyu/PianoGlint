// Follow/practice session helpers: scene stepping, practice click publishing,
// follow cue rendering and the practice restart handshake. The sketch's loop
// still owns the per-iteration MIDI plumbing that drives them.
#include "device_actions.h"

#include "device_state.h"
#include "piano_lights.h"
#include "practice_metronome.h"

bool applyNextScene(uint32_t now) {
    const int index = nextScene(activeScene, scenes.count);
    if (index < 0) return false;
    LightSettings settings = pianoLights.settings();
    static_cast<LightAppearance &>(settings) = scenes.appearance[index];
    pianoLights.configure(settings, now);
    activeScene = index;
    return true;
}

void publishPracticeClicks(uint32_t now, bool active) {
    PracticeClicks snapshot;
    if (active) snapshot = practiceMetronome.upcoming(now);
    portENTER_CRITICAL(&practiceClicksLock);
    practiceClicks = snapshot;
    practiceClicksActive = active;
    portEXIT_CRITICAL(&practiceClicksLock);
    clicksPublishedAt = now;
}

void showFollowGroup(uint32_t now) {
    pianoLights.endPracticeCues();
    const auto &cues = followTimeline.cues();
    const auto &notes = cues.all;
    for (size_t index = 0; index < notes.size(); ++index) {
        if (notes.test(index)) pianoLights.command({false, uint8_t(PianoLights::firstNote + index), 1}, now);
    }
    pianoLights.setPracticeHands(cues.left, cues.right);
    if (playbackPreviewNext) {
        const auto next = followTimeline.nextCues();
        pianoLights.setUpcomingCues(next.all, next.left, next.right, playbackPreviewBrightness);
    }
    if (!playbackRhythm && !playbackBacking) playbackPosition = followTimeline.position();
}

void prepareFollowCues(uint32_t now) {
    waitCueShown = false;
    if (!playbackRhythm && playbackBacking) playbackTimeline.waitAt(followTimeline.position());
    else showFollowGroup(now);
}

PianoKeys snapshotPianoKeys() {
    portENTER_CRITICAL(&pianoKeysLock);
    const auto keys = pianoKeys;
    portEXIT_CRITICAL(&pianoKeysLock);
    return keys;
}

const char *prepareFollow(const SmfSong &song, PlaybackWindow window, MidiPart part, MidiHands hands, uint32_t now) {
    if (!ledReady) return "灯带驱动未就绪";
    const auto &settings = pianoLights.settings();
    const bool visible = settings.follow.mode == FollowLightMode::Custom
        ? settings.follow.brightness != 0
        : settings.brightness != 0 && settings.light_mode != LightMode::Disabled;
    if (!visible) return "请先开启跟弹灯光并提高亮度";
    FollowTimeline::Notes mapped;
    for (size_t index = 0; index < mapped.size(); ++index) {
        mapped.set(index, pianoLights.mappedKey(PianoLights::firstNote + index));
    }
    if (!followTimeline.begin(song, window, mapped, snapshotPianoKeys(), part, hands))
        return "练习范围内没有可亮灯的钢琴音符";
    followStartedAt = now;
    return nullptr;
}

void requestPracticeRestart(uint32_t now) {
    restartLocalSong = true;
    playbackPosition = playbackStart.load();
    playbackCountdown = 0;
    publishPracticeClicks(now, false);
}

// --- playback session state machine (moved out of the sketch's loop) ---
static void silencePlayback() {
    silencePending |= usedChannels;
    usedChannels = 0;
    clearSounding();
    pianoLights.clearAppNotes();
}

void sessionFinishSong(PlaybackState state, const char *error) {
    if (!localSong) return;
    if (playbackRhythm && (rhythmPractice.issues.size() || rhythmPractice.timing.size())) {
        portENTER_CRITICAL(&rhythmReviewLock);
        if (!++latestReview.id) ++latestReview.id;
        latestReview.start = playbackStart;
        latestReview.end = playbackEnd;
        latestReview.issues = rhythmPractice.issues;
        latestReview.timing = rhythmPractice.timing;
        playbackReviewId = latestReview.id;
        portEXIT_CRITICAL(&rhythmReviewLock);
    }
    if (state == PlaybackState::Completed) playbackPosition = localSong->durationMs;
    localSong.reset();
    endLocalSong = false;
    repeatAfterSilence = restartLocalSong = false;
    restartTrigger.configure(0);
    playbackCountdown = 0;
    publishPracticeClicks(millis(), false);
    playbackError = error;
    if (playbackFollow) pianoLights.endPracticeCues();
    silencePlayback();
    playbackState = state;
    Serial0.printf("FILE_PLAYBACK state=%u\n", static_cast<unsigned>(state));
}

void sessionUpdate(bool ready) {
const bool lightQueueLost = lostLightEvent.exchange(false);
    if (lightQueueLost) {
        xQueueReset(toLights);
        sceneTrigger.reset();
        pianoLights.clear();
    }
    if (localSong) {
        const bool resumedApp = appTookOver.exchange(false) || uxQueueMessagesWaiting(toPiano) != 0;
        if (!ready) sessionFinishSong(PlaybackState::Error, "钢琴 USB MIDI 已断开");
        else if (endLocalSong || stopSoundRequested || resumedApp) sessionFinishSong(PlaybackState::Stopped);
        else if (playbackFollow && lightQueueLost)
            sessionFinishSong(PlaybackState::Error, "琴键消息过多，跟弹已停止，请重试");
        else if (restartLocalSong && !repeatAfterSilence) {
            silencePlayback();
            repeatAfterSilence = true;
            pianoLights.endPracticeCues();
        } else if (repeatAfterSilence) {
            if (!silencePending) {
                const uint32_t now = millis();
                const bool rhythm = playbackRhythm;
                const bool manual = restartLocalSong;
                playbackCountdown = rhythm ? practiceMetronome.restart(now, manual) : 0;
                playbackTimeline.restart(now, playbackCountdown.load());
                if (playbackRepeats) loopPulsedAt = now ? now : 1;
                playbackPosition = playbackTimeline.position(now);
                if (playbackBacking) backingPedal.restart();
                if (playbackFollow) {
                    followTimeline.restart();
                    followTimeline.syncKeys(snapshotPianoKeys());
                    followStartedAt = now;
                    prepareFollowCues(now);
                }
                if (rhythm) {
                    publishPracticeClicks(now, practiceMetronome.audible(now));
                    if (manual) {
                        rhythmPractice.begin(followTimeline, playbackSpeed.load());
                        rhythmEarly = rhythmOnTime = rhythmLate = rhythmMissed = 0;
                    } else rhythmPractice.restart(followTimeline);
                    rhythmRoundEnded = false;
                }
                repeatAfterSilence = restartLocalSong = false;
            }
        } else if (playbackFollow && !playbackRhythm && !playbackBacking) {
            if (followTimeline.complete()) sessionFinishSong(PlaybackState::Completed);
        } else {
            const uint32_t now = millis();
            playbackPosition = playbackTimeline.position(now);
            playbackCountdown = playbackTimeline.delayRemaining(now);
            if (playbackRhythm && practiceClicksActive && now - clicksPublishedAt >= 100)
                publishPracticeClicks(now, practiceMetronome.audible(now));
            if (playbackTimeline.complete(now) && (!playbackRhythm || rhythmRoundEnded)) {
                if (playbackTimeline.repeats()) {
                    silencePlayback();
                    repeatAfterSilence = true;
                    if (playbackFollow) pianoLights.endPracticeCues();
                    if (playbackRhythm) publishPracticeClicks(now, false);
                } else {
                    sessionFinishSong(PlaybackState::Completed);
                }
            }
        }
    }
    if (ready != usbReady) {
        usbReady = ready;
        if (!ready) {
            sceneTrigger.reset();
            portENTER_CRITICAL(&pianoKeysLock);
            pianoKeys.clearHeld();
            portEXIT_CRITICAL(&pianoKeysLock);
            xQueueReset(toLights);
            pianoLights.pianoDisconnected();
            portENTER_CRITICAL(&synthesiaLock);
            synthesiaRouter.reset();
            portEXIT_CRITICAL(&synthesiaLock);
            recorder.disconnect(millis());
            xQueueReset(toPiano);
            xQueueReset(toClient);
            silencePending |= usedChannels;
            usedChannels = 0;
            clearSounding();
        }
        Serial0.printf("USB_READY %u\n", ready);
    }
    if (resetSession.exchange(false)) {
        xQueueReset(toPiano);
        xQueueReset(toClient);
        missingBleReleases = 0;
        bleSilencePending = 0;
        bleUsedChannels = 0;
        if (!localSong) {
            xQueueReset(toLights);
            pianoLights.clear();
            silencePending |= usedChannels;
            usedChannels = 0;
            clearSounding();
        }
    }
    const uint16_t missed = missingUsbReleases.exchange(0);
    if (stopSoundRequested || missed) {
        xQueueReset(toPiano);
        clearSounding();
        silencePending |= usedChannels | missed;
        usedChannels = 0;
        if (stopSoundRequested) {
            silencePending = 0xffff;
            stopSoundRequested = false;
            ++stopCount;
        }
        if (missed) {
            ++usbRecoveryCount;
            lastError = "USB_RELEASE_QUEUE_FULL";
        }
    }
}
