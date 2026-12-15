// SPDX-License-Identifier: GPL-3.0-or-later
// CCDigitalRainScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.

#include "config_dialog.h"

#include <commctrl.h>
#include <commdlg.h>

#include <array>
#include <initializer_list>
#include <string>
#include <vector>

#include "resource.h"
#include "saver.h"
#include "settings.h"

namespace {

struct DialogState {
    HINSTANCE instance = nullptr;
    Settings settings;
    std::vector<MonitorInfo> monitors;
    HBRUSH swatchBrush = nullptr;
    COLORREF customColors[16] = {};
};

struct SliderDef {
    int id;
    int valueId;
    int minValue;
    int maxValue;
};

const SliderDef kSliders[] = {
    {IDC_CHARSIZE, IDC_CHARSIZE_VAL, 10, 48},     {IDC_SPEED, IDC_SPEED_VAL, 1, kSpeedLevels},
    {IDC_DENSITY, IDC_DENSITY_VAL, 1, 10}, {IDC_TRAIL, IDC_TRAIL_VAL, 1, 10},
    {IDC_MUTATION, IDC_MUTATION_VAL, 0, 10}, {IDC_MSG_FREQ, IDC_MSG_FREQ_VAL, 1, kFrequencyLevels},
    {IDC_LARGE_FREQ, IDC_LARGE_FREQ_VAL, 1, kFrequencyLevels},
    {IDC_LARGE_DUR, IDC_LARGE_DUR_VAL, kMinLargeDuration, kMaxLargeDuration},
};

void SetPerMinuteLabel(HWND dlg, int id, double perMinute) {
    wchar_t buf[32];
    if (perMinute < 9.95)
        swprintf(buf, 32, L"%.1f/min", perMinute);
    else
        swprintf(buf, 32, L"%d/min", static_cast<int>(perMinute + 0.5));
    SetDlgItemTextW(dlg, id, buf);
}

int GetSlider(HWND dlg, int id) { return static_cast<int>(SendDlgItemMessageW(dlg, id, TBM_GETPOS, 0, 0)); }

void SetSlider(HWND dlg, int id, int value) { SendDlgItemMessageW(dlg, id, TBM_SETPOS, TRUE, value); }

void UpdateSliderLabels(HWND dlg) {
    for (const auto& s : kSliders) SetDlgItemInt(dlg, s.valueId, GetSlider(dlg, s.id), FALSE);

    // Message frequencies are shown as messages per minute, the duration in seconds.
    SetPerMinuteLabel(dlg, IDC_MSG_FREQ_VAL, MessagesPerMinute(GetSlider(dlg, IDC_MSG_FREQ)));
    SetPerMinuteLabel(dlg, IDC_LARGE_FREQ_VAL, LargeMessagesPerMinute(GetSlider(dlg, IDC_LARGE_FREQ)));
    wchar_t buf[32];
    swprintf(buf, 32, L"%d s", GetSlider(dlg, IDC_LARGE_DUR));
    SetDlgItemTextW(dlg, IDC_LARGE_DUR_VAL, buf);
}

void UpdateSwatch(HWND dlg, DialogState* st) {
    const int preset = static_cast<int>(SendDlgItemMessageW(dlg, IDC_COLOR_PRESET, CB_GETCURSEL, 0, 0));
    const COLORREF color = (preset >= 0 && preset < kColorPresetCount) ? kColorPresets[preset].color
                                                                       : st->settings.customColor;
    if (st->swatchBrush) DeleteObject(st->swatchBrush);
    st->swatchBrush = CreateSolidBrush(color);
    InvalidateRect(GetDlgItem(dlg, IDC_COLOR_SWATCH), nullptr, TRUE);
}

void UpdateMessageGroup(HWND dlg, int enableId, int onFirst, int editFirst, std::initializer_list<int> others) {
    const bool enabled = IsDlgButtonChecked(dlg, enableId) == BST_CHECKED;
    for (int id : others) EnableWindow(GetDlgItem(dlg, id), enabled);
    for (int i = 0; i < kMaxMessages; ++i) {
        EnableWindow(GetDlgItem(dlg, onFirst + i), enabled);
        const bool on = IsDlgButtonChecked(dlg, onFirst + i) == BST_CHECKED;
        EnableWindow(GetDlgItem(dlg, editFirst + i), enabled && on);
    }
}

void UpdateMessageControls(HWND dlg) {
    UpdateMessageGroup(dlg, IDC_MSG_ENABLE, IDC_MSG_ON_FIRST, IDC_MSG_FIRST, {IDC_MSG_FREQ, IDC_MSG_TEMPLATES});
    UpdateMessageGroup(dlg, IDC_LARGE_ENABLE, IDC_LARGE_ON_FIRST, IDC_LARGE_FIRST,
                       {IDC_LARGE_FREQ, IDC_LARGE_DUR, IDC_LARGE_TEMPLATES});
}

void FillTexts(HWND dlg, int onFirst, int editFirst, const std::array<std::wstring, kMaxMessages>& texts,
               const std::array<bool, kMaxMessages>& on) {
    for (int i = 0; i < kMaxMessages; ++i) {
        SetDlgItemTextW(dlg, editFirst + i, texts[i].c_str());
        CheckDlgButton(dlg, onFirst + i, on[i] ? BST_CHECKED : BST_UNCHECKED);
    }
}

void ReadTexts(HWND dlg, int onFirst, int editFirst, std::array<std::wstring, kMaxMessages>& texts,
               std::array<bool, kMaxMessages>& on) {
    for (int i = 0; i < kMaxMessages; ++i) {
        wchar_t buf[kMaxMessageLength + 1] = {};
        GetDlgItemTextW(dlg, editFirst + i, buf, kMaxMessageLength + 1);
        texts[i] = buf;
        on[i] = IsDlgButtonChecked(dlg, onFirst + i) == BST_CHECKED;
    }
}

std::wstring MonitorLabel(const MonitorInfo& m) {
    // \\.\DISPLAY2 -> "Display 2"
    std::wstring number;
    for (wchar_t ch : m.device)
        if (ch >= L'0' && ch <= L'9') number += ch;
    wchar_t buf[160];
    swprintf(buf, 160, L"Display %ls: %ld x %ld%ls", number.empty() ? L"?" : number.c_str(),
             m.rect.right - m.rect.left, m.rect.bottom - m.rect.top, m.primary ? L" (primary)" : L"");
    return buf;
}

void FillControls(HWND dlg, DialogState* st) {
    const Settings& s = st->settings;

    SendDlgItemMessageW(dlg, IDC_COLOR_PRESET, CB_SETCURSEL, s.colorPreset, 0);
    SendDlgItemMessageW(dlg, IDC_CHARSET, CB_SETCURSEL, static_cast<int>(s.charSet), 0);
    CheckDlgButton(dlg, IDC_MIRRORED, s.mirrored ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(dlg, IDC_BRIGHT_HEADS, s.brightHeads ? BST_CHECKED : BST_UNCHECKED);

    SetSlider(dlg, IDC_CHARSIZE, s.charSize);
    SetSlider(dlg, IDC_SPEED, s.speed);
    SetSlider(dlg, IDC_DENSITY, s.density);
    SetSlider(dlg, IDC_TRAIL, s.trailLength);
    SetSlider(dlg, IDC_MUTATION, s.mutation);
    SetSlider(dlg, IDC_MSG_FREQ, s.messageFrequency);
    SetSlider(dlg, IDC_LARGE_FREQ, s.largeFrequency);
    SetSlider(dlg, IDC_LARGE_DUR, s.largeDuration);

    int monitorSel = 0;
    if (s.monitorMode == MonitorMode::Primary) monitorSel = 1;
    if (s.monitorMode == MonitorMode::Specific) {
        monitorSel = 1; // device not connected any more -> primary
        for (size_t i = 0; i < st->monitors.size(); ++i)
            if (_wcsicmp(st->monitors[i].device.c_str(), s.monitorDevice.c_str()) == 0)
                monitorSel = static_cast<int>(i) + 2;
    }
    SendDlgItemMessageW(dlg, IDC_MONITOR, CB_SETCURSEL, monitorSel, 0);

    CheckDlgButton(dlg, IDC_MSG_ENABLE, s.messagesEnabled ? BST_CHECKED : BST_UNCHECKED);
    FillTexts(dlg, IDC_MSG_ON_FIRST, IDC_MSG_FIRST, s.messages, s.messageOn);
    CheckDlgButton(dlg, IDC_LARGE_ENABLE, s.largeEnabled ? BST_CHECKED : BST_UNCHECKED);
    FillTexts(dlg, IDC_LARGE_ON_FIRST, IDC_LARGE_FIRST, s.largeMessages, s.largeOn);

    UpdateSliderLabels(dlg);
    UpdateSwatch(dlg, st);
    UpdateMessageControls(dlg);
}

Settings ReadControls(HWND dlg, const DialogState* st) {
    Settings s = st->settings;

    s.colorPreset = static_cast<int>(SendDlgItemMessageW(dlg, IDC_COLOR_PRESET, CB_GETCURSEL, 0, 0));
    s.charSet = static_cast<CharSet>(SendDlgItemMessageW(dlg, IDC_CHARSET, CB_GETCURSEL, 0, 0));
    s.mirrored = IsDlgButtonChecked(dlg, IDC_MIRRORED) == BST_CHECKED;
    s.brightHeads = IsDlgButtonChecked(dlg, IDC_BRIGHT_HEADS) == BST_CHECKED;

    s.charSize = GetSlider(dlg, IDC_CHARSIZE);
    s.speed = GetSlider(dlg, IDC_SPEED);
    s.density = GetSlider(dlg, IDC_DENSITY);
    s.trailLength = GetSlider(dlg, IDC_TRAIL);
    s.mutation = GetSlider(dlg, IDC_MUTATION);
    s.messageFrequency = GetSlider(dlg, IDC_MSG_FREQ);
    s.largeFrequency = GetSlider(dlg, IDC_LARGE_FREQ);
    s.largeDuration = GetSlider(dlg, IDC_LARGE_DUR);

    const int monitorSel = static_cast<int>(SendDlgItemMessageW(dlg, IDC_MONITOR, CB_GETCURSEL, 0, 0));
    if (monitorSel <= 0) {
        s.monitorMode = MonitorMode::All;
        s.monitorDevice.clear();
    } else if (monitorSel == 1) {
        s.monitorMode = MonitorMode::Primary;
        s.monitorDevice.clear();
    } else if (monitorSel - 2 < static_cast<int>(st->monitors.size())) {
        s.monitorMode = MonitorMode::Specific;
        s.monitorDevice = st->monitors[monitorSel - 2].device;
    }

    s.messagesEnabled = IsDlgButtonChecked(dlg, IDC_MSG_ENABLE) == BST_CHECKED;
    ReadTexts(dlg, IDC_MSG_ON_FIRST, IDC_MSG_FIRST, s.messages, s.messageOn);
    s.largeEnabled = IsDlgButtonChecked(dlg, IDC_LARGE_ENABLE) == BST_CHECKED;
    ReadTexts(dlg, IDC_LARGE_ON_FIRST, IDC_LARGE_FIRST, s.largeMessages, s.largeOn);
    s.Clamp();
    return s;
}

void InitControls(HWND dlg, DialogState* st) {
    HWND combo = GetDlgItem(dlg, IDC_COLOR_PRESET);
    for (int i = 0; i < kColorPresetCount; ++i)
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kColorPresets[i].name));
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Custom"));

    combo = GetDlgItem(dlg, IDC_CHARSET);
    for (int i = 0; i < static_cast<int>(CharSet::Count); ++i)
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(CharSetName(static_cast<CharSet>(i))));

    combo = GetDlgItem(dlg, IDC_MONITOR);
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"All monitors"));
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Primary monitor only"));
    for (const auto& m : st->monitors) {
        const std::wstring label = MonitorLabel(m) + L" only";
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }

    for (const auto& s : kSliders) {
        SendDlgItemMessageW(dlg, s.id, TBM_SETRANGE, TRUE, MAKELPARAM(s.minValue, s.maxValue));
        SendDlgItemMessageW(dlg, s.id, TBM_SETPAGESIZE, 0, s.maxValue - s.minValue > 10 ? 3 : 1);
    }

    for (int i = 0; i < kMaxMessages; ++i) {
        SendDlgItemMessageW(dlg, IDC_MSG_FIRST + i, EM_LIMITTEXT, kMaxMessageLength, 0);
        SendDlgItemMessageW(dlg, IDC_LARGE_FIRST + i, EM_LIMITTEXT, kMaxMessageLength, 0);
    }

    wchar_t version[200];
    swprintf(version, 200, L"Version %ls\n(c) 2026 Markus Debus", CCM_VERSION_DISPLAY);
    SetDlgItemTextW(dlg, IDC_VERSION, version);

    // Seed the custom colors of the color picker with the presets.
    for (int i = 0; i < kColorPresetCount && i < 16; ++i) st->customColors[i] = kColorPresets[i].color;
}

void ChooseCustomColor(HWND dlg, DialogState* st) {
    const int preset = static_cast<int>(SendDlgItemMessageW(dlg, IDC_COLOR_PRESET, CB_GETCURSEL, 0, 0));
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = dlg;
    cc.rgbResult = (preset >= 0 && preset < kColorPresetCount) ? kColorPresets[preset].color : st->settings.customColor;
    cc.lpCustColors = st->customColors;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT | CC_ANYCOLOR;
    if (ChooseColorW(&cc)) {
        st->settings.customColor = cc.rgbResult;
        SendDlgItemMessageW(dlg, IDC_COLOR_PRESET, CB_SETCURSEL, kColorPresetCount, 0);
        UpdateSwatch(dlg, st);
    }
}

INT_PTR CALLBACK ConfigDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<DialogState*>(GetWindowLongPtrW(dlg, DWLP_USER));

    switch (msg) {
    case WM_INITDIALOG: {
        st = reinterpret_cast<DialogState*>(lp);
        SetWindowLongPtrW(dlg, DWLP_USER, reinterpret_cast<LONG_PTR>(st));
        HICON icon = LoadIconW(st->instance, MAKEINTRESOURCEW(IDI_APPICON));
        SendMessageW(dlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
        SendMessageW(dlg, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
        InitControls(dlg, st);
        FillControls(dlg, st);
        return TRUE;
    }

    case WM_HSCROLL:
        UpdateSliderLabels(dlg);
        return TRUE;

    case WM_CTLCOLORSTATIC:
        if (st && reinterpret_cast<HWND>(lp) == GetDlgItem(dlg, IDC_COLOR_SWATCH) && st->swatchBrush)
            return reinterpret_cast<INT_PTR>(st->swatchBrush);
        break;

    case WM_COMMAND:
        if ((LOWORD(wp) >= IDC_MSG_ON_FIRST && LOWORD(wp) < IDC_MSG_ON_FIRST + kMaxMessages) ||
            (LOWORD(wp) >= IDC_LARGE_ON_FIRST && LOWORD(wp) < IDC_LARGE_ON_FIRST + kMaxMessages)) {
            UpdateMessageControls(dlg);
            return TRUE;
        }
        switch (LOWORD(wp)) {
        case IDC_COLOR_PRESET:
            if (HIWORD(wp) == CBN_SELCHANGE) UpdateSwatch(dlg, st);
            return TRUE;
        case IDC_COLOR_CUSTOM:
            ChooseCustomColor(dlg, st);
            return TRUE;
        case IDC_MSG_ENABLE:
        case IDC_LARGE_ENABLE:
            UpdateMessageControls(dlg);
            return TRUE;
        case IDC_MSG_TEMPLATES:
        case IDC_LARGE_TEMPLATES: {
            const bool large = LOWORD(wp) == IDC_LARGE_TEMPLATES;
            if (MessageBoxW(dlg, L"Replace all texts in this list with the templates?", L"CCDigitalRainScreenSaver",
                            MB_YESNO | MB_ICONQUESTION) == IDYES) {
                Settings t; // a fresh Settings object holds the templates
                if (large)
                    FillTexts(dlg, IDC_LARGE_ON_FIRST, IDC_LARGE_FIRST, t.largeMessages, t.largeOn);
                else
                    FillTexts(dlg, IDC_MSG_ON_FIRST, IDC_MSG_FIRST, t.messages, t.messageOn);
                UpdateMessageControls(dlg);
            }
            return TRUE;
        }
        case IDC_DEFAULTS: {
            // Keep the message texts - only reset the other options.
            const Settings current = ReadControls(dlg, st);
            st->settings.ResetToDefaults();
            st->settings.messages = current.messages;
            st->settings.messageOn = current.messageOn;
            st->settings.largeMessages = current.largeMessages;
            st->settings.largeOn = current.largeOn;
            FillControls(dlg, st);
            return TRUE;
        }
        case IDC_TEST: {
            const Settings test = ReadControls(dlg, st);
            ShowWindow(dlg, SW_HIDE);
            RunScreenSaver(st->instance, test, true);
            ShowWindow(dlg, SW_SHOW);
            SetForegroundWindow(dlg);
            return TRUE;
        }
        case IDOK:
            st->settings = ReadControls(dlg, st);
            st->settings.Save();
            EndDialog(dlg, IDOK);
            return TRUE;
        case IDCANCEL:
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        }
        break;

    case WM_DESTROY:
        if (st && st->swatchBrush) {
            DeleteObject(st->swatchBrush);
            st->swatchBrush = nullptr;
        }
        break;
    }
    return FALSE;
}

} // namespace

int ShowConfigDialog(HINSTANCE instance, HWND parent) {
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    DialogState state;
    state.instance = instance;
    state.settings.Load();
    state.monitors = EnumerateMonitors();

    const INT_PTR r = DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_CONFIG), parent, ConfigDlgProc,
                                      reinterpret_cast<LPARAM>(&state));
    return r == IDOK ? 0 : 1;
}
