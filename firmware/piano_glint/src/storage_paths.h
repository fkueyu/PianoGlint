// Shared LittleFS names.
#pragma once

namespace storage {

struct DocumentPaths {
  const char *primary;
  const char *backup;
  const char *pending;
};

inline constexpr char settingsPrimary[] = "/pgl_settings.json";
inline constexpr char settingsBackup[] = "/pgl_settings.json.bak";
inline constexpr char settingsPending[] = "/pgl_settings.json.next";
inline constexpr DocumentPaths settingsFiles{settingsPrimary, settingsBackup, settingsPending};

inline constexpr char scenesPrimary[] = "/pgl_scenes.json";
inline constexpr char scenesBackup[] = "/pgl_scenes.json.bak";
inline constexpr char scenesPending[] = "/pgl_scenes.json.next";
inline constexpr DocumentPaths sceneFiles{scenesPrimary, scenesBackup, scenesPending};

inline constexpr char wifiPrimary[] = "/pgl_wifi.json";
inline constexpr char wifiBackup[] = "/pgl_wifi.json.bak";
inline constexpr char wifiPending[] = "/pgl_wifi.json.next";
inline constexpr DocumentPaths wifiFiles{wifiPrimary, wifiBackup, wifiPending};

inline constexpr char midiDirectory[] = "/pgl-midi";
inline constexpr char midiUpload[] = "/pgl-midi/.incoming";
inline constexpr char midiSequence[] = "/pgl-midi/.sequence";
inline constexpr char midiSequenceNext[] = "/pgl-midi/.sequence.next";
inline constexpr char midiPracticeNext[] = "/pgl-midi/.practice.next";
inline constexpr char midiBackupDirectory[] = "/pgl-midi/.backup";
inline constexpr char midiBackupJournal[] = "/pgl-midi/.backup/.journal";
inline constexpr char midiBackupJournalNext[] = "/pgl-midi/.backup/.journal.next";
inline constexpr char recording[] = "/pgl-last.mid";

}  // namespace storage
