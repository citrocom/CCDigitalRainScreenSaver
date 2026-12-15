// SPDX-License-Identifier: GPL-3.0-or-later
// CCDigitalRainScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.

#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "settings.h"

using Microsoft::WRL::ComPtr;

// Process-wide Direct2D / DirectWrite factories.
class Graphics {
public:
    static bool Init();
    static void Shutdown();
    static ID2D1Factory* D2D();
    static IDWriteFactory* DWrite();
};

// One "digital rain" animation rendered into one window (a monitor or the preview box).
class MatrixView {
public:
    MatrixView(HWND hwnd, const Settings& settings, bool preview, unsigned seed);
    ~MatrixView();

    MatrixView(const MatrixView&) = delete;
    MatrixView& operator=(const MatrixView&) = delete;

    void Resize(UINT width, UINT height);
    void Update(double dt);
    void Render();

private:
    struct Drop {
        float head = 0.0f;       // row position of the leading character (fractional)
        float speed = 0.0f;      // rows per second
        float length = 0.0f;     // trail length in rows
        float brightness = 1.0f; // 0..1, gives some depth
        int lastRow = -1;        // last row the head has written a new character into
        int message = -1;        // index into messages_, -1 = none
        int msgOffset = 0;       // first character of the message shown by this drop
        int msgLength = 0;       // number of message characters shown by this drop
        int msgRow = 0;          // grid row of the first message character
    };

    struct Column {
        std::vector<Drop> drops;
    };

    enum Tint { TintBase = 0, TintBright = 1, TintHead = 2, TintCount = 3 };

    void BuildGlyphs();
    void BuildLayout();
    HRESULT CreateDeviceResources();
    void DiscardDeviceResources();
    HRESULT BuildAtlases();

    void SpawnDrop(int col);
    void SpawnMessage();
    uint16_t RandomGlyph();
    float Rand(float lo, float hi);
    int RandInt(int lo, int hi); // inclusive
    double NextMessageDelay();

    void DrawGlyph(Tint tint, uint16_t glyph, float x, float y, float opacity);

    // Large messages: text written across the screen with highlighted rain characters.
    bool BuildLargeMask(const std::wstring& text);
    void UpdateLarge(double dt);
    float LargeAlpha() const;

    HWND hwnd_;
    Settings settings_;
    bool preview_;
    std::mt19937 rng_;

    // Glyphs: [0, randomGlyphCount_) are the random rain glyphs, message glyphs follow.
    std::vector<std::wstring> glyphs_;
    std::vector<bool> glyphMirrored_;
    uint16_t randomGlyphCount_ = 0;
    uint16_t spaceGlyph_ = 0;
    std::vector<std::vector<uint16_t>> messages_;
    std::wstring fontFamily_;
    std::vector<std::wstring> largeTexts_;
    std::vector<float> largeMask_;  // per cell 0..1
    double largeTimer_ = 0.0;       // time until the next large message
    double largeTime_ = -1.0;       // time since the current one started, < 0 = none
    int lastLarge_ = -1;

    // Layout (pixels)
    UINT width_ = 0, height_ = 0;
    float fontPx_ = 20.0f;
    int cellW_ = 16, cellH_ = 22;
    int cols_ = 0, rows_ = 0;
    int offsetX_ = 0;
    std::vector<uint16_t> grid_;
    std::vector<Column> columns_;
    std::vector<uint8_t> rowMask_; // scratch buffer for Render()

    // Animation parameters derived from the settings and the layout
    float baseSpeed_ = 20.0f;   // rows per second
    float baseTrail_ = 20.0f;   // rows
    float spawnRate_ = 0.5f;    // drops per idle column per second
    double mutationRate_ = 0.0; // character changes per second (whole grid)
    double mutationAccu_ = 0.0;
    double messageTimer_ = 0.0;

    // Device resources
    ComPtr<ID2D1HwndRenderTarget> rt_;
    ComPtr<ID2D1Bitmap> atlas_[TintCount];
    int atlasCell_ = 32;
    int atlasCols_ = 1;
};
