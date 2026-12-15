// SPDX-License-Identifier: GPL-3.0-or-later
// CCDigitalRainScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.

#include "matrix_view.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <wincodec.h>

namespace {

ID2D1Factory* g_d2d = nullptr;
IDWriteFactory* g_dwrite = nullptr;

constexpr int kMaxDropsPerColumn = 3;
constexpr int kMaxAtlasSize = 4096;

D2D1_COLOR_F ToColorF(COLORREF c, float mixWhite) {
    auto ch = [mixWhite](BYTE v) {
        const float f = v / 255.0f;
        return f + (1.0f - f) * mixWhite;
    };
    return D2D1::ColorF(ch(GetRValue(c)), ch(GetGValue(c)), ch(GetBValue(c)), 1.0f);
}

bool IsKatakana(wchar_t ch) { return ch >= 0xFF66 && ch <= 0xFF9D; }

std::wstring PickFontFamily(CharSet cs) {
    static const wchar_t* const kJapanese[] = {L"MS Gothic", L"Yu Gothic UI", L"Meiryo UI", L"Yu Gothic",
                                               L"Meiryo", L"MS UI Gothic", L"Consolas"};
    static const wchar_t* const kLatin[] = {L"Consolas", L"Lucida Console", L"Courier New"};

    const bool japanese = (cs == CharSet::Classic || cs == CharSet::Katakana);
    const wchar_t* const* list = japanese ? kJapanese : kLatin;
    const size_t count = japanese ? std::size(kJapanese) : std::size(kLatin);

    ComPtr<IDWriteFontCollection> fonts;
    if (g_dwrite && SUCCEEDED(g_dwrite->GetSystemFontCollection(&fonts, FALSE))) {
        for (size_t i = 0; i < count; ++i) {
            UINT32 index = 0;
            BOOL exists = FALSE;
            if (SUCCEEDED(fonts->FindFamilyName(list[i], &index, &exists)) && exists) return list[i];
        }
    }
    // DirectWrite font fallback will still find glyphs for missing characters.
    return list[0];
}

// Split a message into display cells. Surrogate pairs stay together.
std::vector<std::wstring> SplitIntoCells(const std::wstring& text) {
    std::vector<std::wstring> cells;
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t ch = text[i];
        if (ch < 0x20) continue; // control characters
        if (IS_HIGH_SURROGATE(ch) && i + 1 < text.size() && IS_LOW_SURROGATE(text[i + 1])) {
            cells.push_back(text.substr(i, 2));
            ++i;
        } else if (!IS_LOW_SURROGATE(ch)) {
            cells.emplace_back(1, ch);
        }
    }
    return cells;
}

constexpr double kLargeFadeIn = 1.0;
constexpr double kLargeFadeOut = 1.5;

float SmoothStep(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

std::wstring PickLargeFont() {
    static const wchar_t* const kFonts[] = {L"Arial Black", L"Arial", L"Segoe UI", L"Tahoma"};
    ComPtr<IDWriteFontCollection> fonts;
    if (g_dwrite && SUCCEEDED(g_dwrite->GetSystemFontCollection(&fonts, FALSE))) {
        for (const wchar_t* f : kFonts) {
            UINT32 index = 0;
            BOOL exists = FALSE;
            if (SUCCEEDED(fonts->FindFamilyName(f, &index, &exists)) && exists) return f;
        }
    }
    return L"Arial";
}

std::wstring Trim(const std::wstring& s) {
    const size_t a = s.find_first_not_of(L" \t");
    if (a == std::wstring::npos) return L"";
    const size_t b = s.find_last_not_of(L" \t");
    return s.substr(a, b - a + 1);
}

} // namespace

// ---------------------------------------------------------------------------
// Graphics
// ---------------------------------------------------------------------------

bool Graphics::Init() {
    if (!g_d2d && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_d2d))) return false;
    if (!g_dwrite && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                                reinterpret_cast<IUnknown**>(&g_dwrite))))
        return false;
    return true;
}

void Graphics::Shutdown() {
    if (g_dwrite) { g_dwrite->Release(); g_dwrite = nullptr; }
    if (g_d2d) { g_d2d->Release(); g_d2d = nullptr; }
}

ID2D1Factory* Graphics::D2D() { return g_d2d; }
IDWriteFactory* Graphics::DWrite() { return g_dwrite; }

// ---------------------------------------------------------------------------
// MatrixView
// ---------------------------------------------------------------------------

MatrixView::MatrixView(HWND hwnd, const Settings& settings, bool preview, unsigned seed)
    : hwnd_(hwnd), settings_(settings), preview_(preview), rng_(seed) {
    BuildGlyphs();
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    width_ = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
    height_ = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));
    BuildLayout();
    messageTimer_ = Rand(1.0f, 3.0f);

    if (settings_.largeEnabled) {
        for (int m = 0; m < kMaxMessages; ++m) {
            if (!settings_.largeOn[m]) continue;
            std::wstring text = Trim(settings_.largeMessages[m]);
            if (text.size() > static_cast<size_t>(kMaxMessageLength)) text.resize(kMaxMessageLength);
            if (!text.empty()) largeTexts_.push_back(text);
        }
    }
    largeTimer_ = Rand(3.0f, 6.0f); // first one shortly after the start
}

MatrixView::~MatrixView() { DiscardDeviceResources(); }

float MatrixView::Rand(float lo, float hi) {
    std::uniform_real_distribution<float> d(lo, hi);
    return d(rng_);
}

int MatrixView::RandInt(int lo, int hi) {
    if (hi <= lo) return lo;
    std::uniform_int_distribution<int> d(lo, hi);
    return d(rng_);
}

uint16_t MatrixView::RandomGlyph() {
    return static_cast<uint16_t>(RandInt(0, static_cast<int>(randomGlyphCount_) - 1));
}

double MatrixView::NextMessageDelay() {
    const double perMinute = MessagesPerMinute(settings_.messageFrequency);
    const double mean = 60.0 / perMinute;
    std::exponential_distribution<double> d(1.0 / mean);
    return std::max(0.4, d(rng_));
}

void MatrixView::BuildGlyphs() {
    std::wstring chars;
    std::wstring kana;
    for (wchar_t ch = 0xFF66; ch <= 0xFF9D; ++ch) kana += ch;

    switch (settings_.charSet) {
    case CharSet::Classic: chars = kana + L"0123456789:.\"=*+-<>|Z"; break;
    case CharSet::Katakana: chars = kana; break;
    case CharSet::LatinDigits: chars = L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"; break;
    case CharSet::Binary: chars = L"01"; break;
    case CharSet::Hex: chars = L"0123456789ABCDEF"; break;
    default: chars = kana; break;
    }

    glyphs_.clear();
    glyphMirrored_.clear();
    for (wchar_t ch : chars) {
        glyphs_.emplace_back(1, ch);
        glyphMirrored_.push_back(settings_.mirrored && IsKatakana(ch));
    }
    randomGlyphCount_ = static_cast<uint16_t>(glyphs_.size());

    // Message glyphs are never mirrored, so the text stays readable.
    std::map<std::wstring, uint16_t> lookup;
    auto glyphFor = [&](const std::wstring& cell) -> uint16_t {
        auto it = lookup.find(cell);
        if (it != lookup.end()) return it->second;
        const uint16_t idx = static_cast<uint16_t>(glyphs_.size());
        glyphs_.push_back(cell);
        glyphMirrored_.push_back(false);
        lookup.emplace(cell, idx);
        return idx;
    };
    spaceGlyph_ = glyphFor(L" ");

    messages_.clear();
    if (settings_.messagesEnabled) {
        for (int m = 0; m < kMaxMessages; ++m) {
            if (!settings_.messageOn[m]) continue;
            std::wstring text = Trim(settings_.messages[m]);
            if (text.empty()) continue;
            if (text.size() > static_cast<size_t>(kMaxMessageLength)) text.resize(kMaxMessageLength);
            std::vector<uint16_t> seq;
            for (const auto& cell : SplitIntoCells(text)) seq.push_back(glyphFor(cell));
            if (!seq.empty()) messages_.push_back(std::move(seq));
        }
    }

    fontFamily_ = PickFontFamily(settings_.charSet);
}

void MatrixView::BuildLayout() {
    // Character size is defined for a 1080-line screen and scales with the resolution.
    float px = settings_.charSize * static_cast<float>(height_) / 1080.0f;
    if (preview_) px = std::max(px, 7.0f);
    fontPx_ = std::clamp(px, 6.0f, 160.0f);

    cellH_ = std::max(4, static_cast<int>(std::lround(fontPx_ * 1.12f)));
    cellW_ = std::max(3, static_cast<int>(std::lround(fontPx_ * 0.80f)));
    cols_ = std::max(1, static_cast<int>(width_) / cellW_);
    rows_ = std::max(1, (static_cast<int>(height_) + cellH_ - 1) / cellH_);
    offsetX_ = (static_cast<int>(width_) - cols_ * cellW_) / 2;

    grid_.assign(static_cast<size_t>(cols_) * rows_, 0);
    for (auto& g : grid_) g = RandomGlyph();
    columns_.assign(cols_, Column{});

    // Speed in screen heights per second, so it looks the same on every resolution.
    baseSpeed_ = rows_ * static_cast<float>(SpeedScreensPerSecond(settings_.speed));
    baseTrail_ = std::max(4.0f, rows_ * (0.10f + settings_.trailLength * 0.065f));
    spawnRate_ = 0.06f + settings_.density * 0.085f;
    mutationRate_ = static_cast<double>(cols_) * rows_ * settings_.mutation * 0.012;
    mutationAccu_ = 0.0;
}

void MatrixView::Resize(UINT width, UINT height) {
    width = std::max(1u, width);
    height = std::max(1u, height);
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    BuildLayout();
    largeTime_ = -1.0;
    largeMask_.clear();
    if (rt_) {
        if (FAILED(rt_->Resize(D2D1::SizeU(width_, height_)))) {
            DiscardDeviceResources();
        } else {
            for (auto& a : atlas_) a.Reset();
            if (FAILED(BuildAtlases())) DiscardDeviceResources();
        }
    }
}

HRESULT MatrixView::CreateDeviceResources() {
    if (rt_) return S_OK;
    if (!Graphics::D2D()) return E_FAIL;

    // 96 DPI: one DIP equals one physical pixel; the process is per-monitor DPI aware.
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
        96.0f, 96.0f);
    const D2D1_HWND_RENDER_TARGET_PROPERTIES hwndProps = D2D1::HwndRenderTargetProperties(
        hwnd_, D2D1::SizeU(width_, height_), D2D1_PRESENT_OPTIONS_IMMEDIATELY);

    HRESULT hr = Graphics::D2D()->CreateHwndRenderTarget(props, hwndProps, &rt_);
    if (FAILED(hr)) {
        // No usable GPU (e.g. some remote / virtual sessions): fall back to software rendering.
        D2D1_RENDER_TARGET_PROPERTIES sw = props;
        sw.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        hr = Graphics::D2D()->CreateHwndRenderTarget(sw, hwndProps, &rt_);
        if (FAILED(hr)) return hr;
    }
    rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);

    hr = BuildAtlases();
    if (FAILED(hr)) DiscardDeviceResources();
    return hr;
}

void MatrixView::DiscardDeviceResources() {
    for (auto& a : atlas_) a.Reset();
    rt_.Reset();
}

HRESULT MatrixView::BuildAtlases() {
    if (!rt_ || !Graphics::DWrite()) return E_FAIL;

    const int n = static_cast<int>(glyphs_.size());
    atlasCell_ = std::max(4, static_cast<int>(std::ceil(fontPx_ * 1.5f)));
    atlasCols_ = std::clamp(kMaxAtlasSize / atlasCell_, 1, std::max(1, n));
    const int atlasRows = (n + atlasCols_ - 1) / atlasCols_;
    const D2D1_SIZE_F size = D2D1::SizeF(static_cast<float>(atlasCols_ * atlasCell_),
                                         static_cast<float>(atlasRows * atlasCell_));
    const D2D1_SIZE_U pixelSize = D2D1::SizeU(atlasCols_ * atlasCell_, atlasRows * atlasCell_);

    ComPtr<IDWriteTextFormat> format;
    HRESULT hr = Graphics::DWrite()->CreateTextFormat(fontFamily_.c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                                      DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                      fontPx_, L"en-us", &format);
    if (FAILED(hr)) return hr;
    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    const COLORREF base = settings_.Color();
    const D2D1_COLOR_F colors[TintCount] = {
        ToColorF(base, 0.0f),
        ToColorF(base, 0.45f),
        settings_.brightHeads ? ToColorF(base, 0.85f) : ToColorF(base, 0.45f),
    };

    for (int t = 0; t < TintCount; ++t) {
        ComPtr<ID2D1BitmapRenderTarget> brt;
        hr = rt_->CreateCompatibleRenderTarget(
            size, pixelSize, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &brt);
        if (FAILED(hr)) return hr;

        ComPtr<ID2D1SolidColorBrush> brush;
        hr = brt->CreateSolidColorBrush(colors[t], &brush);
        if (FAILED(hr)) return hr;

        brt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        brt->BeginDraw();
        brt->Clear(D2D1::ColorF(0, 0, 0, 0));
        for (int i = 0; i < n; ++i) {
            const float x = static_cast<float>((i % atlasCols_) * atlasCell_);
            const float y = static_cast<float>((i / atlasCols_) * atlasCell_);
            const D2D1_RECT_F cell = D2D1::RectF(x, y, x + atlasCell_, y + atlasCell_);
            if (glyphMirrored_[i]) {
                brt->SetTransform(
                    D2D1::Matrix3x2F::Scale(-1.0f, 1.0f, D2D1::Point2F(x + atlasCell_ * 0.5f, y + atlasCell_ * 0.5f)));
            } else {
                brt->SetTransform(D2D1::Matrix3x2F::Identity());
            }
            brt->PushAxisAlignedClip(cell, D2D1_ANTIALIAS_MODE_ALIASED);
            brt->DrawText(glyphs_[i].c_str(), static_cast<UINT32>(glyphs_[i].size()), format.Get(), cell,
                          brush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
            brt->PopAxisAlignedClip();
        }
        brt->SetTransform(D2D1::Matrix3x2F::Identity());
        hr = brt->EndDraw();
        if (FAILED(hr)) return hr;
        hr = brt->GetBitmap(&atlas_[t]);
        if (FAILED(hr)) return hr;
    }
    return S_OK;
}

void MatrixView::SpawnDrop(int col) {
    Drop d;
    d.head = -Rand(0.0f, 2.0f);
    d.speed = baseSpeed_ * Rand(0.6f, 1.4f);
    d.length = std::max(4.0f, baseTrail_ * Rand(0.6f, 1.4f));
    d.brightness = Rand(0.0f, 1.0f) < 0.3f ? Rand(0.45f, 0.75f) : Rand(0.8f, 1.0f);
    columns_[col].drops.push_back(d);
}

void MatrixView::SpawnMessage() {
    if (messages_.empty() || cols_ < 1 || rows_ < 3) return;

    // Prefer a message that is not visible at the moment.
    std::vector<bool> active(messages_.size(), false);
    for (const auto& col : columns_)
        for (const auto& d : col.drops)
            if (d.message >= 0) active[d.message] = true;
    std::vector<int> candidates;
    for (int i = 0; i < static_cast<int>(messages_.size()); ++i)
        if (!active[i]) candidates.push_back(i);
    if (candidates.empty()) return; // all messages are on screen - try again later
    const int msg = candidates[RandInt(0, static_cast<int>(candidates.size()) - 1)];
    const int len = static_cast<int>(messages_[msg].size());

    // Messages longer than the screen are word-wrapped and continued in further columns
    // (with one free column in between, so neighbouring parts do not run together).
    const int maxChunk = std::max(1, rows_ - 2);
    const auto& seq = messages_[msg];
    std::vector<std::pair<int, int>> chunks; // offset, length
    for (int pos = 0; pos < len;) {
        while (pos < len && seq[pos] == spaceGlyph_) ++pos;
        if (pos >= len) break;
        int end = std::min(len, pos + maxChunk);
        if (end < len && seq[end] != spaceGlyph_) {
            int cut = end - 1;
            while (cut > pos && seq[cut] != spaceGlyph_) --cut;
            if (cut > pos) end = cut;
        }
        int chunkEnd = end;
        while (chunkEnd > pos && seq[chunkEnd - 1] == spaceGlyph_) --chunkEnd;
        chunks.emplace_back(pos, chunkEnd - pos);
        pos = end;
    }
    if (chunks.empty()) return;
    const int span = static_cast<int>(chunks.size()) * 2 - 1;
    if (span > cols_) return;

    // Prefer a place where the upper part of the columns is free.
    int startCol = -1;
    for (int attempt = 0; attempt < 40 && startCol < 0; ++attempt) {
        const int c = RandInt(0, cols_ - span);
        bool free = true;
        for (size_t k = 0; k < chunks.size() && free; ++k)
            for (const auto& d : columns_[c + 2 * k].drops)
                if (d.head - d.length < rows_ * 0.5f) { free = false; break; }
        // Keep a distance to other messages.
        for (int x = std::max(0, c - 2); x <= std::min(cols_ - 1, c + span + 1) && free; ++x)
            for (const auto& d : columns_[x].drops)
                if (d.message >= 0) { free = false; break; }
        if (free) startCol = c;
    }
    if (startCol < 0) startCol = RandInt(0, cols_ - span);

    const int startRow = (chunks.size() == 1) ? RandInt(0, std::max(0, rows_ - chunks[0].second - 1)) : 1;
    const float speed = baseSpeed_ * 0.8f;
    float delay = 0.0f;
    for (size_t k = 0; k < chunks.size(); ++k) {
        Drop d;
        d.message = msg;
        d.msgOffset = chunks[k].first;
        d.msgLength = chunks[k].second;
        d.msgRow = startRow;
        // Each following column starts writing when the previous one has finished.
        d.head = -1.0f - delay;
        delay += static_cast<float>(startRow + d.msgLength);
        d.speed = speed;
        d.length = std::max(baseTrail_, d.msgLength * 1.6f + 8.0f);
        d.brightness = 1.0f;
        auto& drops = columns_[startCol + 2 * k].drops;
        if (static_cast<int>(drops.size()) >= kMaxDropsPerColumn) drops.erase(drops.begin());
        drops.push_back(d);
    }
}

void MatrixView::Update(double dt) {
    if (cols_ <= 0 || rows_ <= 0) return;
    const float fdt = static_cast<float>(std::clamp(dt, 0.0, 0.1));

    for (int c = 0; c < cols_; ++c) {
        auto& drops = columns_[c].drops;
        for (auto& d : drops) {
            d.head += d.speed * fdt;
            const int newRow = static_cast<int>(std::floor(d.head));
            while (d.lastRow < newRow) {
                ++d.lastRow;
                if (d.lastRow >= 0 && d.lastRow < rows_)
                    grid_[static_cast<size_t>(d.lastRow) * cols_ + c] = RandomGlyph();
            }
        }
        drops.erase(std::remove_if(drops.begin(), drops.end(),
                                   [this](const Drop& d) { return d.head - d.length > rows_ + 1.0f; }),
                    drops.end());

        // New drop when the top of the column is free.
        const bool topFree = drops.empty() || drops.back().head - drops.back().length > 2.0f;
        if (static_cast<int>(drops.size()) < kMaxDropsPerColumn && topFree && Rand(0.0f, 1.0f) < spawnRate_ * fdt)
            SpawnDrop(c);
    }

    // Random character changes all over the grid.
    mutationAccu_ += mutationRate_ * fdt;
    while (mutationAccu_ >= 1.0) {
        mutationAccu_ -= 1.0;
        grid_[static_cast<size_t>(RandInt(0, static_cast<int>(grid_.size()) - 1))] = RandomGlyph();
    }

    UpdateLarge(fdt);

    if (!messages_.empty()) {
        messageTimer_ -= fdt;
        if (messageTimer_ <= 0.0) {
            SpawnMessage();
            messageTimer_ = NextMessageDelay();
        }
    }
}

void MatrixView::DrawGlyph(Tint tint, uint16_t glyph, float x, float y, float opacity) {
    if (opacity <= 0.01f || !atlas_[tint]) return;
    const float sx = static_cast<float>((glyph % atlasCols_) * atlasCell_);
    const float sy = static_cast<float>((glyph / atlasCols_) * atlasCell_);
    const float cs = static_cast<float>(atlasCell_);
    // Center the atlas cell on the grid cell (integer pixels -> 1:1 copy).
    const float dx = std::floor(x + (cellW_ - cs) * 0.5f);
    const float dy = std::floor(y + (cellH_ - cs) * 0.5f);
    const D2D1_RECT_F dst = D2D1::RectF(dx, dy, dx + cs, dy + cs);
    const D2D1_RECT_F src = D2D1::RectF(sx, sy, sx + cs, sy + cs);
    rt_->DrawBitmap(atlas_[tint].Get(), dst, std::min(1.0f, opacity), D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                    src);
}

void MatrixView::Render() {
    if (FAILED(CreateDeviceResources())) return;

    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    rt_->Clear(D2D1::ColorF(0, 0, 0, 1));

    // While a large message is shown, the rest of the rain is dimmed a little.
    const float largeAlpha = LargeAlpha();
    const bool largeActive = largeAlpha > 0.0f && largeMask_.size() == grid_.size();
    const float rainDim = 1.0f - 0.55f * largeAlpha;

    rowMask_.assign(rows_, 0);
    for (int c = 0; c < cols_; ++c) {
        const float x = static_cast<float>(offsetX_ + c * cellW_);

        // Rows occupied by a visible message are not overdrawn by other drops in this column.
        bool anyMask = false;
        for (const auto& d : columns_[c].drops) {
            if (d.message < 0) continue;
            const int from = std::max({0, d.msgRow, static_cast<int>(std::ceil(d.head - d.length))});
            const int to = std::min({rows_ - 1, d.msgRow + d.msgLength - 1, static_cast<int>(std::floor(d.head))});
            for (int r = from; r <= to; ++r) rowMask_[r] = 1;
            anyMask = anyMask || from <= to;
        }

        for (const auto& d : columns_[c].drops) {
            const int headRow = static_cast<int>(std::floor(d.head));
            const int top = std::max(0, static_cast<int>(std::ceil(d.head - d.length)));
            const int bottom = std::min(rows_ - 1, headRow);
            for (int r = top; r <= bottom; ++r) {
                const float dist = d.head - r;
                const float i = 1.0f - dist / d.length;
                if (i <= 0.0f) continue;
                const float y = static_cast<float>(r * cellH_);

                const bool isMsg = d.message >= 0 && r >= d.msgRow && r < d.msgRow + d.msgLength;
                if (!isMsg && anyMask && rowMask_[r]) continue;
                const uint16_t glyph =
                    isMsg ? messages_[d.message][d.msgOffset + (r - d.msgRow)] : grid_[static_cast<size_t>(r) * cols_ + c];

                if (r == headRow) {
                    DrawGlyph(TintHead, glyph, x, y, 1.0f);
                } else if (isMsg) {
                    if (glyph != spaceGlyph_) DrawGlyph(TintBright, glyph, x, y, std::max(0.5f, i));
                } else {
                    const float dim = largeActive ? rainDim + (1.0f - rainDim) * largeMask_[static_cast<size_t>(r) * cols_ + c] : 1.0f;
                    DrawGlyph(TintBase, glyph, x, y, std::pow(i, 1.5f) * d.brightness * dim);
                    if (r == headRow - 1 && settings_.brightHeads) DrawGlyph(TintHead, glyph, x, y, 0.35f);
                }
            }
        }
        if (anyMask) std::fill(rowMask_.begin(), rowMask_.end(), 0);
    }

    // Large message: the characters inside the letters light up.
    if (largeActive) {
        for (int r = 0; r < rows_; ++r) {
            const float y = static_cast<float>(r * cellH_);
            for (int c = 0; c < cols_; ++c) {
                const size_t idx = static_cast<size_t>(r) * cols_ + c;
                const float m = largeMask_[idx];
                if (m <= 0.02f) continue;
                const float x = static_cast<float>(offsetX_ + c * cellW_);
                DrawGlyph(TintBright, grid_[idx], x, y, largeAlpha * m);
                if (m > 0.8f) DrawGlyph(TintHead, grid_[idx], x, y, largeAlpha * 0.25f);
            }
        }
    }

    const HRESULT hr = rt_->EndDraw();
    if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) DiscardDeviceResources();
}

// ---------------------------------------------------------------------------
// Large messages
// ---------------------------------------------------------------------------

float MatrixView::LargeAlpha() const {
    if (largeTime_ < 0.0) return 0.0f;
    const double hold = settings_.largeDuration;
    double a;
    if (largeTime_ < kLargeFadeIn)
        a = largeTime_ / kLargeFadeIn;
    else if (largeTime_ < kLargeFadeIn + hold)
        a = 1.0;
    else
        a = 1.0 - (largeTime_ - kLargeFadeIn - hold) / kLargeFadeOut;
    return static_cast<float>(std::clamp(a, 0.0, 1.0));
}

void MatrixView::UpdateLarge(double dt) {
    if (largeTexts_.empty()) return;

    if (largeTime_ >= 0.0) {
        largeTime_ += dt;
        if (largeTime_ > kLargeFadeIn + settings_.largeDuration + kLargeFadeOut) {
            largeTime_ = -1.0;
            const double mean = 60.0 / LargeMessagesPerMinute(settings_.largeFrequency);
            std::exponential_distribution<double> d(1.0 / mean);
            largeTimer_ = std::max(1.0, d(rng_));
        }
        return;
    }

    largeTimer_ -= dt;
    if (largeTimer_ > 0.0) return;

    // Pick a text, avoiding the previous one when there is a choice.
    int pick = RandInt(0, static_cast<int>(largeTexts_.size()) - 1);
    if (largeTexts_.size() > 1 && pick == lastLarge_)
        pick = (pick + 1 + RandInt(0, static_cast<int>(largeTexts_.size()) - 2)) % static_cast<int>(largeTexts_.size());
    lastLarge_ = pick;

    if (BuildLargeMask(largeTexts_[pick]))
        largeTime_ = 0.0;
    else
        largeTimer_ = 10.0; // rendering failed - try again later
}

// Renders the text in software into a small bitmap (one cell = sub x sub samples,
// corrected for the non-square cells) and converts the coverage into a per-cell mask.
bool MatrixView::BuildLargeMask(const std::wstring& text) {
    if (!Graphics::D2D() || !Graphics::DWrite() || cols_ < 4 || rows_ < 3) return false;

    const int sub = 4;
    const UINT w = static_cast<UINT>(cols_ * sub);
    const UINT h = static_cast<UINT>(std::max(1L, std::lround(rows_ * sub * static_cast<float>(cellH_) / cellW_)));

    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))))
        return false;
    ComPtr<IWICBitmap> bitmap;
    if (FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))) return false;

    ComPtr<ID2D1RenderTarget> target;
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);
    if (FAILED(Graphics::D2D()->CreateWicBitmapRenderTarget(bitmap.Get(), props, &target))) return false;

    // Find the largest font size where every word fits the width and all lines fit the height.
    static const std::wstring family = PickLargeFont();
    const float maxW = w * 0.92f, maxH = h * 0.85f;
    std::vector<std::wstring> words;
    for (size_t pos = 0; pos < text.size();) {
        const size_t end = text.find(L' ', pos);
        const std::wstring word = text.substr(pos, end == std::wstring::npos ? std::wstring::npos : end - pos);
        if (!word.empty()) words.push_back(word);
        if (end == std::wstring::npos) break;
        pos = end + 1;
    }

    ComPtr<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS metrics{};
    float size = h * 0.5f;
    for (int attempt = 0; attempt < 60 && size >= 4.0f; ++attempt, size *= 0.92f) {
        ComPtr<IDWriteTextFormat> format;
        if (FAILED(Graphics::DWrite()->CreateTextFormat(family.c_str(), nullptr, DWRITE_FONT_WEIGHT_BLACK,
                                                        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size,
                                                        L"en-us", &format)))
            return false;
        format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

        bool wordsFit = true;
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        for (const auto& word : words) {
            ComPtr<IDWriteTextLayout> wl;
            DWRITE_TEXT_METRICS wm{};
            if (FAILED(Graphics::DWrite()->CreateTextLayout(word.c_str(), static_cast<UINT32>(word.size()),
                                                            format.Get(), 100000.0f, 100000.0f, &wl)) ||
                FAILED(wl->GetMetrics(&wm)) || wm.width > maxW) {
                wordsFit = false;
                break;
            }
        }
        if (!wordsFit) continue;

        format->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        layout.Reset();
        if (FAILED(Graphics::DWrite()->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format.Get(),
                                                        maxW, static_cast<float>(h), &layout)) ||
            FAILED(layout->GetMetrics(&metrics)))
            return false;
        if (metrics.height <= maxH) break;
        layout.Reset();
    }
    if (!layout) return false;

    ComPtr<ID2D1SolidColorBrush> brush;
    if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &brush))) return false;
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0, 0, 0, 0));
    target->DrawTextLayout(D2D1::Point2F((w - maxW) * 0.5f, (h - metrics.height) * 0.5f), layout.Get(), brush.Get());
    if (FAILED(target->EndDraw())) return false;

    WICRect rect{0, 0, static_cast<INT>(w), static_cast<INT>(h)};
    ComPtr<IWICBitmapLock> lock;
    if (FAILED(bitmap->Lock(&rect, WICBitmapLockRead, &lock))) return false;
    UINT stride = 0, bufSize = 0;
    BYTE* data = nullptr;
    if (FAILED(lock->GetStride(&stride)) || FAILED(lock->GetDataPointer(&bufSize, &data)) || !data) return false;

    largeMask_.assign(grid_.size(), 0.0f);
    for (int r = 0; r < rows_; ++r) {
        const UINT y0 = static_cast<UINT>(static_cast<double>(r) * h / rows_);
        const UINT y1 = std::max(y0 + 1, static_cast<UINT>(static_cast<double>(r + 1) * h / rows_));
        for (int c = 0; c < cols_; ++c) {
            unsigned sum = 0, count = 0;
            for (UINT y = y0; y < y1 && y < h; ++y) {
                const BYTE* row = data + static_cast<size_t>(y) * stride;
                for (UINT x = c * sub; x < static_cast<UINT>((c + 1) * sub); ++x) {
                    sum += row[x * 4 + 3]; // alpha = coverage
                    ++count;
                }
            }
            const float coverage = count ? sum / (255.0f * count) : 0.0f;
            largeMask_[static_cast<size_t>(r) * cols_ + c] = SmoothStep(0.25f, 0.6f, coverage);
        }
    }
    return true;
}
