#include "mosquito_setup.h"
#include "ff.h"
extern "C" {
#include "game.h"
#include "game_engine/ticket_service.h"
#include "audio.h"
}
#include "game_engine/audio.h"
#include <stdio.h>
#include <string.h>

namespace {
constexpr char kPath[] = "0:/GAMES/MOSQUITO_ATTACK.ini";
constexpr char kTempPath[] = "0:/GAMES/MOSQUITO_ATTACK.tmp";
constexpr char kBackupPath[] = "0:/GAMES/MOSQUITO_ATTACK.bak";
constexpr uint32_t kDefaultDuration = 240;
constexpr uint32_t kDefaultDivider = 5;
constexpr uint32_t kMinDuration = 60;
constexpr uint32_t kMaxDuration = 1800;
constexpr uint32_t kMinDivider = 1;
constexpr uint32_t kMaxDivider = 100;
constexpr uint32_t kDefaultGameVolume = 50;
constexpr uint32_t kMaxGameVolume = 100;
constexpr uint32_t kDefaultMasterVolume = 100;
constexpr uint32_t kStart = 1u << 0;
constexpr uint32_t kSetup = 1u << 1;
constexpr uint32_t kUp = 1u << 2;
constexpr uint32_t kDown = 1u << 3;
constexpr uint32_t kContinue = 1u << 4;

struct Settings {
    uint32_t duration = kDefaultDuration;
    uint32_t divider = kDefaultDivider;
    bool motor_high = true;
    bool sensor_high = true;
    uint32_t game_volume = kDefaultGameVolume;
    uint32_t master_volume = kDefaultMasterVolume;
    bool music_enabled = true;
    bool sfx_enabled = true;
};

Settings saved;
Settings working;
bool menu_open = false;
bool editing = false;
unsigned selected = 0;
bool save_error = false;
bool button_test = false;
uint32_t button_test_last = 0;

void apply_settings() {
    game_set_runtime_settings(working.duration, working.divider);
    game_engine_ticket_service_set_polarity(working.motor_high, working.sensor_high);
    audio_set_volume(static_cast<uint8_t>(working.game_volume));
    game_engine_audio_set_master_volume(static_cast<uint8_t>(working.master_volume));
    // Do not change runtime DEMO/PLAY audio routing from the setup menu.
    // The launcher owns these gates; setup only edits the saved preferences.
}

bool read_settings_file(const char* path, Settings& s) {
    s = Settings{};
    FIL file{};
    if (f_open(&file, path, FA_READ) != FR_OK) return false;

    char data[256]{};
    UINT bytes_read = 0;
    const FRESULT read_result = f_read(&file, data, sizeof(data) - 1, &bytes_read);
    const FRESULT close_result = f_close(&file);
    if (read_result != FR_OK || close_result != FR_OK || bytes_read == sizeof(data) - 1)
        return false;

    data[bytes_read] = 0;
    unsigned fields = 0;
    char* line = strtok(data, "\r\n");
    while (line) {
        unsigned value = 0;
        char extra = 0;
        if (strncmp(line, "DurationSeconds=", 16) == 0) {
            if ((fields & 1u) || sscanf(line, "DurationSeconds=%u%c", &value, &extra) != 1 ||
                value < kMinDuration || value > kMaxDuration) return false;
            s.duration = value;
            fields |= 1u;
        } else if (strncmp(line, "TicketDivider=", 14) == 0) {
            if ((fields & 2u) || sscanf(line, "TicketDivider=%u%c", &value, &extra) != 1 ||
                value < kMinDivider || value > kMaxDivider) return false;
            s.divider = value;
            fields |= 2u;
        } else if (strncmp(line, "MotorActiveHigh=", 16) == 0) {
            if ((fields & 4u) || sscanf(line, "MotorActiveHigh=%u%c", &value, &extra) != 1 ||
                value > 1u) return false;
            s.motor_high = value != 0;
            fields |= 4u;
        } else if (strncmp(line, "SensorActiveHigh=", 17) == 0) {
            if ((fields & 8u) || sscanf(line, "SensorActiveHigh=%u%c", &value, &extra) != 1 ||
                value > 1u) return false;
            s.sensor_high = value != 0;
            fields |= 8u;
        } else if (strncmp(line, "GameVolume=", 11) == 0) {
            if ((fields & 16u) || sscanf(line, "GameVolume=%u%c", &value, &extra) != 1 ||
                value > kMaxGameVolume) return false;
            s.game_volume = value;
            fields |= 16u;
        } else if (strncmp(line, "MusicEnabled=", 13) == 0) {
            if ((fields & 32u) || sscanf(line, "MusicEnabled=%u%c", &value, &extra) != 1 || value > 1u) return false;
            s.music_enabled = value != 0;
            fields |= 32u;
        } else if (strncmp(line, "SfxEnabled=", 11) == 0) {
            if ((fields & 64u) || sscanf(line, "SfxEnabled=%u%c", &value, &extra) != 1 || value > 1u) return false;
            s.sfx_enabled = value != 0;
            fields |= 64u;
        } else if (line[0] != '[') {
            return false;
        }
        line = strtok(nullptr, "\r\n");
    }
    return (fields & 15u) == 15u && (fields & ~127u) == 0;
}

bool remove_file_if_exists(const char* path) {
    FILINFO info{};
    const FRESULT result = f_stat(path, &info);
    if (result == FR_NO_FILE || result == FR_NO_PATH) return true;
    return result == FR_OK && f_unlink(path) == FR_OK;
}

enum class SettingsLoadResult { Defaults, Primary, Backup, Temporary };

SettingsLoadResult load_settings(Settings& s) {
    Settings candidate{};
    if (read_settings_file(kPath, candidate)) {
        s = candidate;
        (void)remove_file_if_exists(kTempPath);
        (void)remove_file_if_exists(kBackupPath);
        return SettingsLoadResult::Primary;
    }

    if (read_settings_file(kBackupPath, candidate)) {
        (void)remove_file_if_exists(kPath);
        (void)f_rename(kBackupPath, kPath);
        (void)remove_file_if_exists(kTempPath);
        s = candidate;
        return SettingsLoadResult::Backup;
    }

    if (read_settings_file(kTempPath, candidate)) {
        (void)remove_file_if_exists(kPath);
        (void)f_rename(kTempPath, kPath);
        s = candidate;
        return SettingsLoadResult::Temporary;
    }

    s = Settings{};
    return SettingsLoadResult::Defaults;
}

bool same_settings(const Settings& a, const Settings& b) {
    return a.duration == b.duration && a.divider == b.divider &&
           a.motor_high == b.motor_high && a.sensor_high == b.sensor_high &&
           a.game_volume == b.game_volume && a.music_enabled == b.music_enabled &&
           a.sfx_enabled == b.sfx_enabled;
}

bool save_settings(const Settings& s) {
    char data[192];
    const int length = snprintf(data, sizeof(data),
        "[GAME]\r\nDurationSeconds=%lu\r\nTicketDivider=%lu\r\n"
        "[IO]\r\nMotorActiveHigh=%u\r\nSensorActiveHigh=%u\r\n"
        "[AUDIO]\r\nGameVolume=%lu\r\nMusicEnabled=%u\r\nSfxEnabled=%u\r\n",
        static_cast<unsigned long>(s.duration),
        static_cast<unsigned long>(s.divider),
        s.motor_high ? 1u : 0u, s.sensor_high ? 1u : 0u,
        static_cast<unsigned long>(s.game_volume),
        s.music_enabled ? 1u : 0u, s.sfx_enabled ? 1u : 0u);
    if (length <= 0 || static_cast<size_t>(length) >= sizeof(data)) return false;

    if (!remove_file_if_exists(kTempPath)) return false;
    FIL file{};
    if (f_open(&file, kTempPath, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    UINT written = 0;
    const FRESULT write_result = f_write(&file, data, static_cast<UINT>(length), &written);
    const FRESULT sync_result = write_result == FR_OK && written == static_cast<UINT>(length)
        ? f_sync(&file) : FR_INT_ERR;
    const FRESULT close_result = f_close(&file);
    if (write_result != FR_OK || sync_result != FR_OK || close_result != FR_OK ||
        written != static_cast<UINT>(length)) return false;

    Settings verify{};
    if (!read_settings_file(kTempPath, verify) || !same_settings(verify, s)) return false;

    FILINFO info{};
    const FRESULT stat_result = f_stat(kPath, &info);
    const bool had_primary = stat_result == FR_OK;
    if (!had_primary && stat_result != FR_NO_FILE && stat_result != FR_NO_PATH) return false;
    if (!remove_file_if_exists(kBackupPath)) return false;
    if (had_primary && f_rename(kPath, kBackupPath) != FR_OK) return false;

    if (f_rename(kTempPath, kPath) != FR_OK) {
        if (had_primary) (void)f_rename(kBackupPath, kPath);
        return false;
    }

    if (!read_settings_file(kPath, verify) || !same_settings(verify, s)) {
        (void)remove_file_if_exists(kPath);
        if (had_primary) (void)f_rename(kBackupPath, kPath);
        return false;
    }

    if (had_primary) (void)remove_file_if_exists(kBackupPath);
    return true;
}

void begin_menu() {
    working = saved;
    selected = 0;
    editing = false;
    save_error = false;
    button_test = false;
    button_test_last = 0;
    menu_open = true;
    apply_settings();
}

void close_cancel() {
    working = saved;
    apply_settings();
    editing = false;
    menu_open = false;
    save_error = false;
}

void change_value(int direction) {
    switch (selected) {
    case 0: working.motor_high = direction > 0; break;
    case 1: working.sensor_high = direction > 0; break;
    case 2:
        if (direction > 0 && working.duration < kMaxDuration) working.duration += 60;
        if (direction < 0 && working.duration > kMinDuration) working.duration -= 60;
        break;
    case 3:
        if (direction > 0 && working.divider < kMaxDivider) ++working.divider;
        if (direction < 0 && working.divider > kMinDivider) --working.divider;
        break;
    case 4:
        if (direction > 0 && working.master_volume < 100u) ++working.master_volume;
        if (direction < 0 && working.master_volume > 0) --working.master_volume;
        break;
    case 5:
        if (direction > 0 && working.game_volume < kMaxGameVolume) ++working.game_volume;
        if (direction < 0 && working.game_volume > 0) --working.game_volume;
        break;
    case 6: working.music_enabled = !working.music_enabled; break;
    case 7: working.sfx_enabled = !working.sfx_enabled; break;
    default: break;
    }
    apply_settings();
}

uint8_t glyph(char c) {
    if (c >= 'A' && c <= 'Z') return static_cast<uint8_t>(c - 'A');
    if (c >= '0' && c <= '9') return static_cast<uint8_t>(26 + c - '0');
    if (c == ':') return 36;
    if (c == '-') return 37;
    if (c == '.') return 38;
    return 39;
}
constexpr uint8_t font[40][5] = {
    {7,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,6,4,7},
    {7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,7},
    {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{7,5,5,5,7},
    {7,5,7,4,4},{7,5,5,7,1},{7,5,7,6,5},{7,4,7,1,7},{7,2,2,2,2},
    {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},
    {7,1,2,4,7},
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
    {0,2,0,2,0},{0,0,7,0,0},{0,0,2,0,0},{0,0,0,0,0}
};

void draw_text(uint16_t* line, int y, const char* text, int x, int top,
               int scale, uint16_t color) {
    const int row = y - top;
    if (row < 0 || row >= 5 * scale) return;
    const unsigned glyph_row = static_cast<unsigned>(row / scale);
    for (int i = 0; text[i]; ++i) {
        const uint8_t bits = font[glyph(text[i])][glyph_row];
        for (int col = 0; col < 3; ++col) {
            if ((bits & (1u << (2 - col))) == 0) continue;
            for (int sx = 0; sx < scale; ++sx) {
                const int px = x + i * 4 * scale + col * scale + sx;
                if (px >= 0 && px < 320) line[px] = color;
            }
        }
    }
}
} // namespace

enum class ConfigFileState { Missing, Present, Error };
ConfigFileState config_file_state(const char* path) {
    FILINFO info{};
    const FRESULT result = f_stat(path, &info);
    if (result == FR_OK) return ConfigFileState::Present;
    if (result == FR_NO_FILE || result == FR_NO_PATH) return ConfigFileState::Missing;
    return ConfigFileState::Error;
}

extern "C" void mosquito_setup_init(void) {
    const SettingsLoadResult result = load_settings(saved);
    saved.master_volume = game_engine_audio_get_master_volume();
    working = saved;
    apply_settings();
    const char* status = result == SettingsLoadResult::Primary ? "Loaded" :
                         result == SettingsLoadResult::Backup ? "Recovered backup" :
                         result == SettingsLoadResult::Temporary ? "Recovered temp" : "Defaults";
    printf("[SETUP] %s %s: time=%lu min divider=%lu motor=%s sensor=%s game=%lu%% master=%lu%% music=%s sfx=%s\r\n",
           status, kPath,
           static_cast<unsigned long>(saved.duration / 60u),
           static_cast<unsigned long>(saved.divider),
           saved.motor_high ? "HIGH" : "LOW",
           saved.sensor_high ? "HIGH" : "LOW",
           static_cast<unsigned long>(saved.game_volume),
           static_cast<unsigned long>(saved.master_volume),
           saved.music_enabled ? "ON" : "OFF", saved.sfx_enabled ? "ON" : "OFF");
    if (result == SettingsLoadResult::Defaults) {
        const ConfigFileState primary = config_file_state(kPath);
        const ConfigFileState backup = config_file_state(kBackupPath);
        const ConfigFileState temporary = config_file_state(kTempPath);
        const bool any_present = primary == ConfigFileState::Present ||
                                 backup == ConfigFileState::Present ||
                                 temporary == ConfigFileState::Present;
        const bool any_error = primary == ConfigFileState::Error ||
                               backup == ConfigFileState::Error ||
                               temporary == ConfigFileState::Error;
        const char* reason = any_error ? "I/O ERROR" :
                             any_present ? "INVALID CONFIG" : "CONFIG MISSING";
        printf("[SETUP] %s; defaults active, existing files preserved\r\n", reason);
    }
}
extern "C" void mosquito_setup_button(uint32_t events) {
    if (button_test) {
        if (events & kSetup) { button_test_last = kSetup; return; }
        if (events & kStart) { button_test = false; return; }
        if (events & kUp) { button_test_last = kUp; return; }
        if (events & kDown) { button_test_last = kDown; return; }
        if (events & kContinue) { button_test_last = kContinue; return; }
        return;
    }
    if (events & kSetup) {
        if (menu_open) close_cancel();
        else begin_menu();
        return;
    }
    if (!menu_open) return;
    if (events & kStart) {
        if (selected == 8 && !editing) {
            button_test = true;
            button_test_last = 0;
            return;
        }
        if (selected == 9 && !editing) {
            if (save_settings(working) && game_engine_audio_save_settings(static_cast<uint8_t>(working.master_volume))) {
                saved = working;
                menu_open = false;
                editing = false;
                save_error = false;
                printf("[SETUP] Saved and verified: time=%lu min divider=%lu motor=%s sensor=%s game=%lu%% master=%lu%% music=%s sfx=%s\r\n",
                       static_cast<unsigned long>(saved.duration / 60u),
                       static_cast<unsigned long>(saved.divider),
                       saved.motor_high ? "HIGH" : "LOW",
                       saved.sensor_high ? "HIGH" : "LOW",
                       static_cast<unsigned long>(saved.game_volume),
                       static_cast<unsigned long>(saved.master_volume),
                       saved.music_enabled ? "ON" : "OFF", saved.sfx_enabled ? "ON" : "OFF");
            } else {
                save_error = true;
                printf("[SETUP] ERROR: save/readback failed for %s\r\n", kPath);
            }
        } else {
            editing = !editing;
            if (!editing) apply_settings();
        }
        return;
    }
    if (events & kUp) {
        if (editing) change_value(1);
        else selected = selected == 0 ? 9 : selected - 1;
    } else if (events & kDown) {
        if (editing) change_value(-1);
        else selected = (selected + 1) % 10;
    }
}

extern "C" int mosquito_setup_is_open(void) { return menu_open ? 1 : 0; }

extern "C" void mosquito_setup_draw_line(uint16_t* line, int y) {
    if (!menu_open || !line || y < 42 || y > 220) return;
    constexpr uint16_t bg = 0x2104, edge = 0x7BEF, white = 0xFFFF;
    constexpr uint16_t accent = 0x07FF, selected_bg = 0x4010, error = 0xF800;
    for (int x = 24; x <= 296; ++x)
        line[x] = (y == 42 || y == 220 || x == 24 || x == 296) ? edge : bg;
    draw_text(line, y, button_test ? "BUTTON TEST" : "GAME SETTINGS", 92, 48, 2, accent);
    if (button_test) {
        const char* names[5] = {"START_KEEPER GP22", "SETUP GP21", "UP GP26", "DOWN GP27", "CONTINUE GP5"};
        const uint32_t masks[5] = {kStart, kSetup, kUp, kDown, kContinue};
        for (unsigned i = 0; i < 5; ++i) {
            draw_text(line, y, names[i], 52, 76 + static_cast<int>(i) * 17, 1, white);
            draw_text(line, y, button_test_last == masks[i] ? "PRESSED" : "READY",
                      210, 76 + static_cast<int>(i) * 17, 1,
                      button_test_last == masks[i] ? accent : white);
        }
        draw_text(line, y, "START_KEEPER TO RETURN", 54, 174, 1, white);
        return;
    }
    const char* labels[10] = {"MOTOR", "SENSOR", "GAME TIME", "TICKET DIVIDER", "MASTER VOL", "GAME VOL", "MUSIC", "SFX", "BUTTON TEST", "SAVE AND EXIT"};
    char value[16];
    const int row_top = 64 + static_cast<int>(selected) * 12;
    if (y >= row_top && y < row_top + 11)
        for (int x = 34; x < 287; ++x) line[x] = selected_bg;
    for (unsigned i = 0; i < 10; ++i) {
        const int top = 66 + static_cast<int>(i) * 12;
        if (i == 0) snprintf(value, sizeof(value), "%s", working.motor_high ? "HIGH" : "LOW");
        else if (i == 1) snprintf(value, sizeof(value), "%s", working.sensor_high ? "HIGH" : "LOW");
        else if (i == 2) snprintf(value, sizeof(value), "%02lu MIN", static_cast<unsigned long>(working.duration / 60));
        else if (i == 3) snprintf(value, sizeof(value), "%03lu", static_cast<unsigned long>(working.divider));
        else if (i == 4) snprintf(value, sizeof(value), "%03lu%%", static_cast<unsigned long>(working.master_volume));
        else if (i == 5) snprintf(value, sizeof(value), "%03lu%%", static_cast<unsigned long>(working.game_volume));
        else if (i == 6) snprintf(value, sizeof(value), "%s", working.music_enabled ? "ON" : "OFF");
        else if (i == 7) snprintf(value, sizeof(value), "%s", working.sfx_enabled ? "ON" : "OFF");
        else value[0] = 0;
        draw_text(line, y, labels[i], 43, top, 1, i == selected ? accent : white);
        if (value[0]) draw_text(line, y, value, 218, top, 1, i == selected ? accent : white);
    }
    draw_text(line, y, editing ? "UP DOWN CHANGE ENTER OK" : "UP DOWN SELECT ENTER EDIT",
              47, 202, 1, white);
    if (save_error) draw_text(line, y, "SAVE ERROR", 126, 200, 1, error);
}
