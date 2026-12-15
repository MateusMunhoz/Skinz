#include "MenuView.hpp"
#include "SkinRarity.hpp"
#include "BoundedCache.hpp"
#include "FontResources.h"
#include "../cs2/SkyCatalog.hpp"
#include <windowsx.h>
#include <objidl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cwchar>
#include <map>
#include <random>
#include <tuple>
#include <vector>
#include <stdexcept>
// gdiplus.h usa min/max sem qualificacao e o projeto compila com NOMINMAX.
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>

namespace ui {
namespace {
using namespace Gdiplus;

// Grafite neutro, como aco escovado; selecao e controles em branco-osso. Cor so onde o
// jogo ja da significado a ela: raridade da skin, equipe (CT/T), StatTrak e "aplicado".
namespace Palette {
constexpr unsigned Window = 0x15171a, Panel = 0x1b1e21, Rail = 0x111315, Inset = 0x0d0f11;
constexpr unsigned Plate = 0x1e2125, Raised = 0x2b3035, Hover = 0x24282c, Key = 0x30353b, Scroll = 0x34393f;
constexpr unsigned Border = 0x272b30, BorderStrong = 0x3a4046, DotIdle = 0x5c6268, Faint = 0x6e7378;
constexpr unsigned Text = 0xecebe7, Muted = 0xa4a8ab;
constexpr unsigned Accent = 0xecebe7, AccentHover = 0xffffff, OnAccent = 0x15171a, Good = 0x6fcf8f;
constexpr unsigned StatTrak = 0xcf6a32; // laranja do contador StatTrak no jogo
constexpr unsigned None = 0xff000000; // "sem preenchimento" / "sem borda"
}
// Tres colunas: armas a esquerda (sempre visiveis, com a skin atual de cada uma),
// skins da arma no meio e os ajustes da skin escolhida a direita. Tudo vale na hora.
namespace Layout {
constexpr float W = 1200, H = 696, TitleH = 52;
constexpr float RailW = 232, RowH = 30, GroupH = 30;
constexpr float CatalogX = RailW, InspectorX = 824, CatalogW = InspectorX - CatalogX;
constexpr float SearchY = 64, SearchH = 34, HeadingY = 106, GridTop = 136, GridX = CatalogX + 16;
constexpr float CardW = 132, CardH = 104, CardGap = 10, StickerCardH = 64;
constexpr int Columns = 4;
constexpr float IX = InspectorX + 20, IW = W - InspectorX - 40;
constexpr float PreviewY = 64, PreviewH = 142, HeadY = 216;
constexpr float WearLabelY = 274, SliderY = 300, SliderKnob = 14, ConditionY = 320;
constexpr float SeedLabelY = 354, SeedY = 374, SeedH = 32;
constexpr float StatY = 418;
constexpr float StickerLabelY = 462, StickerY = 482, StickerTile = 52;
constexpr float PlacementY = 546, PlacementH = 30, ReadoutY = 582;
constexpr float RemoveY = 648;
}

// Inter embutida (Fonts.rc): Sans = Regular, Semibold = SemiBold, Mono = Medium (numeros),
// Display = SemiBold, Condensed = Inter Display SemiBold (titulos grandes). Sem o recurso: Segoe UI.
enum class Face { Sans, Semibold, Mono, Display, Condensed };
enum class ThumbState { Ready, Missing, Pending };
namespace Section {
constexpr int Title = 0, Rail = 1, Catalog = 2, Inspector = 3, Count = 4;
const RectF Bounds[Count] = {
    {0, 0, Layout::W, Layout::TitleH},
    {0, Layout::TitleH, Layout::RailW, Layout::H - Layout::TitleH},
    {Layout::CatalogX, Layout::TitleH, Layout::CatalogW, Layout::H - Layout::TitleH},
    {Layout::InspectorX, Layout::TitleH, Layout::W - Layout::InspectorX, Layout::H - Layout::TitleH}};
}
enum class Hit { None, Close, RailItem, Search, Skin, Condition, Slider, SeedMinus, SeedPlus, SeedField, SeedRandom,
                 Remove, ScrollThumb, RailThumb, StatToggle, StatField, StickerSlot, StickerClear, Sticker, StickerBack,
                 Team, StickerMove, SkyOpen, Sky, SkyBack, PresetOpen, PresetBack, PresetFilter, PresetName, PresetSave, PresetSelect, PresetLoad, PresetDelete, KeychainOpen, KeychainClear, Keychain, KeychainBack, KeychainMove };
// Botoes de posicao do adesivo (argumento de Hit::StickerMove). No chaveiro (Hit::KeychainMove)
// os mesmos botoes movem x (setas horizontais), z (verticais) e y (os dois do meio).
enum StickerMove : int { MoveLeft, MoveRight, MoveUp, MoveDown, RotateLeft, RotateRight, MoveReset, MoveCount };
constexpr unsigned TeamColor[2] = {0x6fa8ff, 0xf0b35a}; // CT, T
enum class Field { None, Seed, StatTrak }; // campo numerico recebendo digitos
struct HitRegion { RectF bounds; Hit hit; int argument; };

Color Rgb(unsigned hex) { return Color(255, (hex >> 16) & 255, (hex >> 8) & 255, hex & 255); }
// Mistura opaca de duas cores (t = 0 -> a, t = 1 -> b): tons suaves sem pintar com alfa.
constexpr unsigned Mix(unsigned a, unsigned b, float t) noexcept {
    unsigned out = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const float x = static_cast<float>((a >> shift) & 255), y = static_cast<float>((b >> shift) & 255);
        out |= static_cast<unsigned>(x + (y - x) * t + 0.5f) << shift;
    }
    return out;
}
Color Rgba(unsigned hex, BYTE alpha) { return Color(alpha, (hex >> 16) & 255, (hex >> 8) & 255, hex & 255); }
unsigned RarityColor(const cs2::CatalogSkin* skin) noexcept {
    const auto* rarity = skin ? FindRarity(skin->weapon, skin->paint) : nullptr;
    return rarity ? rarity->color : 0u;
}

std::wstring KnifeLabel(unsigned definition) {
    const auto* knife = cs2::FindKnife(definition);
    std::wstring label = knife ? knife->name : L"Faca";
    const std::wstring suffix = L" Knife";
    if (label.size() > suffix.size() && label.compare(label.size() - suffix.size(), suffix.size(), suffix) == 0)
        label.resize(label.size() - suffix.size());
    return label;
}
std::wstring ModelLabel(unsigned definition) {
    if (const auto* glove = cs2::FindGloveModel(definition)) return glove->name;
    return KnifeLabel(definition);
}
std::wstring Fixed(float value, int decimals) {
    wchar_t text[32]{};
    std::swprintf(text, 32, L"%.*f", decimals, static_cast<double>(value));
    return text;
}

// Grupos da lista de armas, na ordem exibida.
constexpr int CategoryCount = 7;
const wchar_t* const CategoryNames[CategoryCount] = {
    L"Pistolas", L"SMGs", L"Rifles", L"Pesadas", L"Facas", L"Luvas", L"Agentes"};
int CategoryOf(Kind kind) noexcept {
    switch (kind) {
    case Kind::Pistol: return 0;
    case Kind::Smg: return 1;
    case Kind::Rifle: return 2;
    case Kind::Heavy: case Kind::Utility: return 3;
    case Kind::Knife: return 4;
    case Kind::Glove: return 5;
    case Kind::Agent: return 6;
    }
    return 2;
}
// Faixas de desgaste do jogo (Nova de Fabrica ... Veterana de Guerra).
struct Condition { const wchar_t* shortName; float low, high; };
const Condition Conditions[5] = {
    {L"FN", 0.00f, 0.07f}, {L"MW", 0.07f, 0.15f}, {L"FT", 0.15f, 0.38f}, {L"WW", 0.38f, 0.45f}, {L"BS", 0.45f, 1.0f}};
const wchar_t* const ConditionNames[5] = {
    L"Nova de fábrica", L"Pouco usada", L"Testada em campo", L"Bem desgastada", L"Veterana de guerra"};
bool ConditionAvailable(const Condition& condition, const cs2::CatalogSkin& skin) noexcept {
    return skin.maxWear >= condition.low && skin.minWear < condition.high;
}
bool ConditionHolds(const Condition& condition, float wear) noexcept {
    return wear >= condition.low && (wear < condition.high || condition.high >= 1.0f);
}

// Use the window owner's existing message pump instead of GDI+'s background
// thread. RAII also covers a failure while constructing the rest of the view.
struct GdiRuntime {
    ULONG_PTR token = 0, notification = 0;
    GdiplusStartupOutput output{};
    GdiRuntime() {
        GdiplusStartupInput input;
        input.SuppressBackgroundThread = TRUE;
        if (GdiplusStartup(&token, &input, &output) != Ok)
            throw std::runtime_error("GDI+ initialization failed");
        if (output.NotificationHook(&notification) != Ok) {
            GdiplusShutdown(token); token = 0;
            throw std::runtime_error("GDI+ message notifications failed");
        }
    }
    ~GdiRuntime() {
        output.NotificationUnhook(notification);
        GdiplusShutdown(token);
    }
    GdiRuntime(const GdiRuntime&) = delete;
    GdiRuntime& operator=(const GdiRuntime&) = delete;
};

// Buffer persistente da janela: desenhada aqui e copiada com BitBlt.
struct BackBuffer {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    int width = 0, height = 0;
    void Release() noexcept {
        if (dc) { SelectObject(dc, previous); DeleteDC(dc); dc = nullptr; }
        if (bitmap) { DeleteObject(bitmap); bitmap = nullptr; }
        width = height = 0;
    }
    // true quando o buffer foi (re)criado e precisa ser desenhado por inteiro.
    bool Ensure(HDC target, int w, int h) {
        if (dc && w == width && h == height) return false;
        Release();
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = w; info.bmiHeader.biHeight = -h;
        info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        dc = CreateCompatibleDC(target);
        bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
        if (!bitmap) { Release(); return false; }
        previous = SelectObject(dc, bitmap);
        width = w; height = h;
        return true;
    }
};
// Estado de hover/arrasto da janela.
struct Pointer {
    Hit hot = Hit::None;
    int argument = -1;
    RectF bounds;
    bool tracking = false, rehover = false;
};
// Linha da lista de armas: titulo de grupo, arma, modelo de faca ou de luva.
struct RailItem {
    enum Type { Header, Equipment, Knife, Glove } type;
    int index; unsigned definition; std::wstring name, detail; bool active, selected; int category; float y;
    unsigned rarity = 0; // cor da raridade da skin equipada (0 = nenhuma)
};
} // namespace

struct MenuView::Impl {
    MenuModel& model;
    std::wstring thumbnails;
    std::wstring status;
    GdiRuntime gdiplus;
    float scale = 1;
    // Declarada antes de `fonts`: as fontes privadas tem que morrer antes da colecao.
    std::unique_ptr<PrivateFontCollection> embedded;
    bool embeddedLoaded = false;
    std::map<std::pair<int, int>, std::unique_ptr<Font>> fonts;
    // Miniaturas ja reduzidas ao tamanho em que sao desenhadas (bitmap nulo = arquivo ausente).
    // Depois que o cartao vai para `tiles`, a miniatura so volta a ser usada quando o
    // estado do cartao muda (hover/selecao): basta caber o que esta na tela.
    BoundedCache<std::pair<unsigned, int>, std::unique_ptr<Bitmap>> images{48};
    // Imagem grande do inspetor (~5x um cartao): cache proprio e pequeno para nao
    // ocupar as vagas das miniaturas com skins selecionadas ha muito tempo.
    BoundedCache<std::pair<unsigned, int>, std::unique_ptr<Bitmap>> previews{4};
    BoundedCache<std::uint32_t, std::unique_ptr<Bitmap>> stickerImages{64};
    // Cartoes ja renderizados (skin + estado): rolar a grade vira copia de bitmaps.
    BoundedCache<std::pair<const cs2::CatalogSkin*, int>, std::unique_ptr<Bitmap>> tiles{160};
    std::unique_ptr<StringFormat> lineFormat, paragraphFormat;
    std::array<std::vector<HitRegion>, Section::Count> regions; // areas clicaveis, por secao
    std::vector<HitRegion>* marking = nullptr;
    BackBuffer buffer;
    Pointer pointer;
    Graphics* g = nullptr; // valido apenas durante uma pintura
    RectF clip;
    HWND mainWindow = nullptr;
    // Ceu do mapa: leitura do id atual e escolha (aplica e salva na hora; 0 = original).
    std::function<std::uint16_t()> skyGet;
    std::function<void(std::uint16_t)> skySet;
    bool skyPicker = false;
    // Painel de presets: lista a esquerda, skins do preset escolhido a direita.
    bool presetPanel = false;
    int presetFilter = -1;           // -1 todos, 0 CT, 1 T
    int presetSelected = -1;         // indice em model.Presets()
    int presetConfirmDelete = -1;    // 1o clique em Excluir pede confirmacao
    std::wstring presetName, presetStatus;
    float presetListScroll = 0, presetListMax = 0, presetDetailScroll = 0, presetDetailMax = 0;
    // Lista filtrada e ordenada do catalogo: refeita so quando a arma ou a busca mudam.
    std::vector<const cs2::CatalogSkin*> visible;
    std::wstring visibleQuery;
    std::size_t visibleTotal = 0;
    unsigned visibleDefinition = 0;
    bool visibleValid = false;
    // A pintura roda na thread de janela do jogo: decodificar PNG e reduzir custa
    // cerca de 1 ms por miniatura. Cada pintura carrega ao menos uma e para ao
    // passar do orcamento; o resto fica para as proximas pinturas.
    static constexpr double LoadBudgetMs = 2.0;
    LONGLONG loadDeadline = 0;
    bool loadedThisPaint = false, loadsPending = false;
    Hit drag = Hit::None;
    float scroll = 0, scrollMax = 0, thumbY = 0, thumbTravel = 0, dragOffset = 0;
    // Lista de armas: itens (refeitos a cada pintura da coluna) e rolagem propria.
    std::vector<RailItem> rail;
    float railScroll = 0, railMax = 0, railThumbY = 0, railThumbTravel = 0;
    bool revealRail = true;
    std::array<bool, CategoryCount> collapsed{}; // grupos da lista de armas recolhidos (clique no titulo)
    bool replaceQuery = false;
    bool reveal = true; // rolar ate a skin selecionada na proxima pintura
    Field editing = Field::None;
    std::wstring editText;
    // Grade do meio no modo adesivo: escolhendo o adesivo do slot `stickerSlot`.
    int stickerSlot = -1;
    std::vector<const cs2::StickerKit*> stickerVisible;
    std::wstring stickerQuery;
    bool stickerValid = false;
    // Grade do meio no modo chaveiro.
    bool keychainPicker = false;
    std::vector<const cs2::KeychainKit*> keychainVisible;
    std::wstring keychainQuery;
    bool keychainValid = false;
    std::mt19937 random{std::random_device{}()};

    Impl(MenuModel& menuModel, std::wstring directory)
        : model(menuModel), thumbnails(std::move(directory)) {
        for (auto* format : {&lineFormat, &paragraphFormat}) {
            *format = std::make_unique<StringFormat>(StringFormat::GenericTypographic());
            const bool wrap = format == &paragraphFormat;
            const auto flags = (*format)->GetFormatFlags() & ~StringFormatFlagsLineLimit;
            (*format)->SetFormatFlags(wrap ? flags : flags | StringFormatFlagsNoWrap);
            (*format)->SetTrimming(wrap ? StringTrimmingNone : StringTrimmingEllipsisCharacter);
            (*format)->SetLineAlignment(wrap ? StringAlignmentNear : StringAlignmentCenter);
        }
        float dpi = 96;
        if (const auto screen = GetDC(nullptr)) { dpi = static_cast<float>(GetDeviceCaps(screen, LOGPIXELSX)); ReleaseDC(nullptr, screen); }
        RECT work{0, 0, 1920, 1080};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        scale = std::min({dpi / 96.0f, (work.right - work.left - 16) / Layout::W, (work.bottom - work.top - 16) / Layout::H});
        scale = std::max(scale, 0.5f);
    }
    Bitmap* StickerImage(std::uint32_t id) { return ArtImage(id, L"stickers", id); }
    // Arte opcional de chaveiro: thumbs/keychains/<id>.png (sem ela, o cartao mostra o nome).
    Bitmap* KeychainImage(std::uint32_t id) { return ArtImage(0x80000000u | id, L"keychains", id); }
    Bitmap* ArtImage(std::uint32_t key, const wchar_t* folder, std::uint32_t id) {
        if (thumbnails.empty()) return nullptr;
        if (const auto* found = stickerImages.Find(key)) return found->get();
        const auto path = thumbnails + L"\\" + folder + L"\\" + std::to_wstring(id) + L".png";
        std::unique_ptr<Bitmap> image;
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
            auto file = std::make_unique<Bitmap>(path.c_str());
            if (file->GetLastStatus() == Ok && file->GetWidth() && file->GetHeight()) image = std::move(file);
        }
        return stickerImages.Insert(key, std::move(image)).get();
    }
    ~Impl() {
        fonts.clear(); embedded.reset(); images.Clear(); previews.Clear(); tiles.Clear(); stickerImages.Clear(); lineFormat.reset(); paragraphFormat.reset();
        buffer.Release(); // objetos GDI+ morrem antes do shutdown
    }

    // ---- recursos -------------------------------------------------------
    // Carrega as Inter do RCDATA do modulo que contem este codigo (DLL no jogo, exe na previa).
    PrivateFontCollection* Embedded() {
        if (embeddedLoaded) return embedded.get();
        embeddedLoaded = true;
        HMODULE module = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&RarityColor), &module);
        auto collection = std::make_unique<PrivateFontCollection>();
        int added = 0;
        for (const int id : {IDR_FONT_INTER_REGULAR, IDR_FONT_INTER_MEDIUM, IDR_FONT_INTER_SEMIBOLD, IDR_FONT_INTER_DISPLAY_SEMIBOLD}) {
            const auto resource = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10)); // RT_RCDATA
            const auto handle = resource ? LoadResource(module, resource) : nullptr;
            const void* bytes = handle ? LockResource(handle) : nullptr;
            const auto size = resource ? SizeofResource(module, resource) : 0;
            // Recursos ficam mapeados enquanto o modulo vive: a colecao pode apontar para eles.
            if (bytes && size && collection->AddMemoryFont(bytes, static_cast<INT>(size)) == Ok) ++added;
        }
        if (added) embedded = std::move(collection);
        return embedded.get();
    }
    Font& GetFont(Face face, float size) {
        auto& slot = fonts[{static_cast<int>(face), static_cast<int>(size * 10 + 0.5f)}];
        if (slot) return *slot;
        // Nomes de familia das Inter estaticas (tabela name, ID 1).
        static const wchar_t* const inter[5] = {L"Inter", L"Inter SemiBold", L"Inter Medium", L"Inter SemiBold", L"Inter Display SemiBold"};
        if (auto* collection = Embedded()) {
            FontFamily family(inter[static_cast<int>(face)], collection);
            if (family.GetLastStatus() == Ok) {
                auto font = std::make_unique<Font>(&family, size, FontStyleRegular, UnitPixel);
                if (font->GetLastStatus() == Ok) { slot = std::move(font); return *slot; }
            }
        }
        static const wchar_t* const families[5][3] = {
            {L"Segoe UI Variable Text", L"Segoe UI", nullptr},
            {L"Segoe UI Variable Text Semibold", L"Segoe UI Semibold", nullptr},
            {L"Segoe UI Semibold", L"Segoe UI", nullptr},
            {L"Segoe UI Semibold", L"Segoe UI", nullptr},
            {L"Segoe UI Variable Display Semib", L"Segoe UI Semibold", nullptr}};
        for (const auto* name : families[static_cast<int>(face)]) {
            if (!name) continue;
            FontFamily family(name);
            if (family.IsAvailable()) { slot = std::make_unique<Font>(&family, size, FontStyleRegular, UnitPixel); return *slot; }
        }
        const bool bold = face == Face::Semibold || face == Face::Display || face == Face::Condensed;
        slot = std::make_unique<Font>(FontFamily::GenericSansSerif(), size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        return *slot;
    }
    // Miniatura da skin na resolucao exata de desenho; poucas novas por pintura.
    ThumbState Thumbnail(unsigned weapon, int paint, bool preview, Bitmap*& image) {
        image = nullptr;
        auto& cache = preview ? previews : images;
        const auto key = std::make_pair(weapon, paint);
        if (const auto* found = cache.Find(key)) { image = found->get(); return image ? ThumbState::Ready : ThumbState::Missing; }
        if (thumbnails.empty()) return ThumbState::Missing;
        if (!preview) {
            if (!LoadBudgetLeft()) { loadsPending = true; return ThumbState::Pending; }
            loadedThisPaint = true;
        }
        const float boxWidth = (preview ? Layout::IW - 24 : Layout::CardW - 16) * scale;
        const float boxHeight = (preview ? Layout::PreviewH - 12 : 64.0f) * scale;
        std::unique_ptr<Bitmap> loaded;
        for (const auto* extension : {L".png", L".jpg"}) {
            const auto path = thumbnails + L"\\" + std::to_wstring(weapon) + L"_" + std::to_wstring(paint) + extension;
            if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
            Bitmap file(path.c_str());
            const auto width = static_cast<INT>(file.GetWidth()), height = static_cast<INT>(file.GetHeight());
            if (file.GetLastStatus() != Ok || width <= 0 || height <= 0) continue;
            const float ratio = std::min(boxWidth / width, boxHeight / height);
            const INT targetWidth = std::max(1, static_cast<INT>(width * ratio + 0.5f));
            const INT targetHeight = std::max(1, static_cast<INT>(height * ratio + 0.5f));
            auto copy = std::make_unique<Bitmap>(targetWidth, targetHeight, PixelFormat32bppPARGB);
            Graphics canvas(copy.get());
            canvas.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            canvas.SetPixelOffsetMode(PixelOffsetModeHalf);
            ImageAttributes attributes;
            attributes.SetWrapMode(WrapModeTileFlipXY); // evita borda escura na reducao
            canvas.DrawImage(&file, Rect(0, 0, targetWidth, targetHeight), 0, 0, width, height, UnitPixel, &attributes);
            loaded = std::move(copy);
            break;
        }
        image = cache.Insert(key, std::move(loaded)).get();
        return image ? ThumbState::Ready : ThumbState::Missing;
    }
    bool LoadBudgetLeft() const {
        if (!loadedThisPaint) return true; // garante progresso: uma por pintura
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        return now.QuadPart < loadDeadline;
    }
    void StartLoadBudget() {
        LARGE_INTEGER now{}, frequency{};
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&frequency);
        loadDeadline = now.QuadPart + static_cast<LONGLONG>(frequency.QuadPart * LoadBudgetMs / 1000.0);
        loadedThisPaint = false;
        loadsPending = false;
    }

    // ---- primitivas de desenho ------------------------------------------
    void Fill(const RectF& box, unsigned color) { SolidBrush brush(Rgb(color)); g->FillRectangle(&brush, box); }
    void Round(RectF box, float radius, unsigned fill, unsigned border = Palette::None, bool dashed = false) {
        if (border != Palette::None) box.Inflate(-0.5f, -0.5f);
        const float d = std::min({radius * 2, box.Width, box.Height});
        GraphicsPath path;
        path.AddArc(box.X, box.Y, d, d, 180, 90);
        path.AddArc(box.GetRight() - d, box.Y, d, d, 270, 90);
        path.AddArc(box.GetRight() - d, box.GetBottom() - d, d, d, 0, 90);
        path.AddArc(box.X, box.GetBottom() - d, d, d, 90, 90);
        path.CloseFigure();
        if (fill != Palette::None) { SolidBrush brush(Rgb(fill)); g->FillPath(&brush, &path); }
        if (border != Palette::None) {
            Pen pen(Rgb(border), 1);
            if (dashed) pen.SetDashStyle(DashStyleDash);
            g->DrawPath(&pen, &path);
        }
    }
    void Dot(float x, float y, float size, unsigned color) { SolidBrush brush(Rgb(color)); g->FillEllipse(&brush, x, y, size, size); }
    float TextWidth(const std::wstring& text, Font& font) {
        RectF bounds;
        g->MeasureString(text.c_str(), -1, &font, PointF(0, 0), lineFormat.get(), &bounds);
        return bounds.Width;
    }
    void Text(const std::wstring& text, Font& font, unsigned color, const RectF& box,
        StringAlignment horizontal = StringAlignmentNear, bool wrap = false) {
        auto& format = wrap ? *paragraphFormat : *lineFormat;
        format.SetAlignment(horizontal);
        SolidBrush brush(Rgb(color));
        g->DrawString(text.c_str(), -1, &font, box, &format, &brush);
    }
    void Cross(const RectF& box, unsigned color, float half = 5) {
        Pen stroke(Rgb(color), 1.6f);
        stroke.SetStartCap(LineCapRound); stroke.SetEndCap(LineCapRound);
        const float cx = box.X + box.Width / 2, cy = box.Y + box.Height / 2;
        g->DrawLine(&stroke, cx - half, cy - half, cx + half, cy + half);
        g->DrawLine(&stroke, cx + half, cy - half, cx - half, cy + half);
    }
    void PlusMinus(const RectF& box, bool plus) {
        Pen stroke(Rgb(Palette::Text), 1.5f);
        stroke.SetStartCap(LineCapRound); stroke.SetEndCap(LineCapRound);
        const float cx = box.X + box.Width / 2, cy = box.Y + box.Height / 2;
        g->DrawLine(&stroke, cx - 5, cy, cx + 5, cy);
        if (plus) g->DrawLine(&stroke, cx, cy - 5, cx, cy + 5);
    }
    static void Configure(Graphics& canvas, float scale) {
        canvas.SetSmoothingMode(SmoothingModeAntiAlias);
        canvas.SetPixelOffsetMode(PixelOffsetModeHalf);
        canvas.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        canvas.ScaleTransform(scale, scale);
    }
    bool Sees(const RectF& area) const { return clip.IntersectsWith(area); }
    // Copia um bitmap 1:1 com o canto em (x, y) logicos, em pixels do dispositivo.
    void Blit(Bitmap* image, float x, float y) {
        const auto state = g->Save();
        g->ResetTransform();
        g->SetInterpolationMode(InterpolationModeNearestNeighbor);
        g->DrawImage(image, static_cast<INT>(std::floor(x * scale + 0.5f)), static_cast<INT>(std::floor(y * scale + 0.5f)),
            static_cast<INT>(image->GetWidth()), static_cast<INT>(image->GetHeight()));
        g->Restore(state);
    }
    // Copia a miniatura (ja no tamanho final) centralizada em `box`, em pixels do dispositivo.
    void Picture(Bitmap* image, const RectF& box) {
        const INT width = static_cast<INT>(image->GetWidth()), height = static_cast<INT>(image->GetHeight());
        const INT x = static_cast<INT>(std::floor((box.X + box.Width / 2) * scale - width / 2.0f + 0.5f));
        const INT y = static_cast<INT>(std::floor((box.Y + box.Height / 2) * scale - height / 2.0f + 0.5f));
        const auto state = g->Save();
        g->ResetTransform();
        g->SetInterpolationMode(InterpolationModeNearestNeighbor);
        g->DrawImage(image, x, y, width, height);
        g->Restore(state);
    }
    bool IsHot(Hit hit, int argument = 0) const {
        return drag == Hit::None && pointer.hot == hit && pointer.argument == argument;
    }
    void Mark(const RectF& bounds, Hit hit, int argument = 0) { marking->push_back({bounds, hit, argument}); }
    bool Begin(int section) {
        if (!clip.IntersectsWith(Section::Bounds[section])) return false;
        marking = &regions[section];
        marking->clear();
        return true;
    }
    // Rotulo pequeno de um ajuste (acima do controle).
    void Label(const wchar_t* text, float y, bool enabled = true) {
        Text(text, GetFont(Face::Display, 13), enabled ? Palette::Muted : Palette::Faint, {Layout::IX, y - 1, 160, 18});
    }
    void Switch(const RectF& box, bool on, bool enabled) {
        Round(box, box.Height / 2, on ? Palette::Accent : enabled ? Palette::BorderStrong : Palette::Border);
        const float knob = box.Height - 6;
        Dot(on ? box.GetRight() - 3 - knob : box.X + 3, box.Y + 3, knob, on ? Palette::OnAccent : enabled ? Palette::Muted : Palette::Faint);
    }
    // Campo numerico: mostra `value`, ou o texto sendo digitado quando `which` esta em edicao.
    void NumberField(const RectF& field, Field which, Hit hit, const std::wstring& value, bool enabled) {
        const bool active = editing == which;
        Round(field, 6, Palette::Inset, active ? Palette::Accent : enabled && IsHot(hit) ? Palette::Faint : Palette::BorderStrong);
        auto& mono = GetFont(Face::Mono, 16);
        const std::wstring shown = active ? editText : value;
        Text(shown, mono, enabled ? Palette::Text : Palette::Faint, field, StringAlignmentCenter);
        if (active) {
            const float width = TextWidth(shown, mono);
            Fill({field.X + field.Width / 2 + width / 2 + 2, field.Y + field.Height / 2 - 8, 1, 16}, Palette::Text);
        }
    }
    void Square(const RectF& box, Hit hit, int argument, bool enabled = true) {
        Round(box, 6, enabled && IsHot(hit, argument) ? Palette::Key : Palette::Plate, Palette::BorderStrong);
    }

    // ---- barra de titulo: nome, equipe, ceu e fechar ----------------------
    void DrawTitleBar() {
        using namespace Layout;
        if (!Begin(Section::Title)) return;
        Fill({0, 0, W, TitleH}, Palette::Panel);
        Fill({0, TitleH - 1, W, 1}, Palette::Border);
        // Marca: as sete cores de raridade do jogo, da mais comum a mais rara.
        static constexpr unsigned spectrum[] = {0xb0c3d9, 0x5e98d9, 0x4b69ff, 0x8847ff, 0xd32ce6, 0xeb4b4b, 0xe4ae39};
        for (int i = 0; i < 7; ++i) Fill({18.0f + i * 4, 19, 3, 14}, spectrum[i]);
        auto& title = GetFont(Face::Display, 17);
        Text(L"SkinChanger", title, Palette::Text, {54, 0, 160, TitleH});
        Text(L"Insert mostra ou esconde", GetFont(Face::Sans, 12), Palette::Faint,
            {54 + TextWidth(L"SkinChanger", title) + 14, 1, 200, TitleH});
        const RectF close(W - 46, 8, 36, 36);
        if (IsHot(Hit::Close)) Round(close, 6, Palette::Key);
        Cross(close, IsHot(Hit::Close) ? Palette::Text : Palette::Muted);
        Mark(close, Hit::Close);
        float right = close.X - 8;
        {
            const RectF presets(right - 86, 9, 86, 34);
            Round(presets, 6, presetPanel ? Palette::Raised : IsHot(Hit::PresetOpen) ? Palette::Key : Palette::Inset,
                presetPanel ? Palette::Accent : Palette::Border);
            Text(L"Presets", GetFont(Face::Display, 13.5f), presetPanel || !model.Presets().empty() ? Palette::Text : Palette::Muted,
                presets, StringAlignmentCenter);
            if (!model.Presets().empty()) Dot(presets.GetRight() - 12, presets.Y + 7, 5, Palette::Good);
            Mark(presets, Hit::PresetOpen);
            right = presets.X - 8;
        }
        if (skyGet && skySet) {
            const RectF skyButton(right - 64, 9, 64, 34);
            const bool custom = skyGet() != 0;
            Round(skyButton, 6, skyPicker ? Palette::Raised : IsHot(Hit::SkyOpen) ? Palette::Key : Palette::Inset,
                skyPicker ? Palette::Accent : Palette::Border);
            Text(L"Céu", GetFont(Face::Display, 13.5f), custom || skyPicker ? Palette::Text : Palette::Muted, skyButton, StringAlignmentCenter);
            if (custom) Dot(skyButton.GetRight() - 12, skyButton.Y + 7, 5, Palette::Good); // ceu trocado
            Mark(skyButton, Hit::SkyOpen);
            right = skyButton.X - 8;
        }

        // Preset em edicao: CT ou T (cada equipe com suas proprias skins). Pilula segmentada:
        // o lado ativo ganha um tom suave da cor da equipe, com borda na mesma cor.
        constexpr float OptionW = 56, Pad = 3;
        const RectF teams(right - (OptionW * 2 + Pad * 2), 9, OptionW * 2 + Pad * 2, 34);
        Round(teams, 17, Palette::Inset, Palette::Border);
        for (int i = 0; i < 2; ++i) {
            const RectF option(teams.X + Pad + i * OptionW, teams.Y + Pad, OptionW, teams.Height - Pad * 2);
            const bool selected = static_cast<int>(model.CurrentTeam()) == i;
            if (selected) Round(option, 14, Mix(Palette::Inset, TeamColor[i], 0.24f), Mix(Palette::Inset, TeamColor[i], 0.62f));
            else if (IsHot(Hit::Team, i)) Round(option, 14, Palette::Hover);
            Text(i == 0 ? L"CT" : L"T", GetFont(Face::Semibold, 13),
                selected ? Mix(TeamColor[i], 0xffffff, 0.55f) : IsHot(Hit::Team, i) ? Palette::Text : Palette::Muted,
                option, StringAlignmentCenter);
            Mark(option, Hit::Team, i);
        }
    }

    // ---- lista de armas (sempre visivel) -----------------------------------
    // Grupos na ordem de CategoryNames; em Facas/Luvas os itens sao os modelos.
    void BuildRail() {
        using namespace Layout;
        rail.clear();
        float y = 6;
        for (int category = 0; category < CategoryCount; ++category) {
            const std::size_t start = rail.size();
            rail.push_back({RailItem::Header, -1, 0, CategoryNames[category], L"", false, false, category, y});
            y += GroupH;
            if (category == 4 || category == 5) {
                const bool glove = category == 5;
                const auto slot = glove ? GloveSlot : KnifeSlot;
                const auto profile = model.Saved(slot);
                const auto count = glove ? std::size(cs2::GloveModels) : std::size(cs2::KnifeModels);
                for (std::size_t i = 0; i < count; ++i) {
                    const auto definition = glove ? cs2::GloveModels[i].definition : cs2::KnifeModels[i].definition;
                    const bool equipped = profile.enabled && profile.knifeDefinition == definition;
                    const auto* skin = equipped ? FindEquipmentSkin(definition, profile.paintKit) : nullptr;
                    rail.push_back({glove ? RailItem::Glove : RailItem::Knife, static_cast<int>(i), definition, ModelLabel(definition),
                        skin ? ShortName(*skin) : (equipped ? L"Vanilla" : L""), equipped,
                        model.Slot() == slot && model.Draft().knifeDefinition == definition, category, y, RarityColor(skin)});
                    y += RowH;
                }
            } else {
                for (int i = 0; i < static_cast<int>(std::size(EquipmentList)); ++i) {
                    const auto& equipment = EquipmentList[i];
                    if (CategoryOf(equipment.kind) != category || !model.Available(static_cast<std::size_t>(i))) continue;
                    const auto profile = model.Saved(equipment.definition);
                    const auto* skin = FindEquipmentSkin(MenuModel::CatalogDefinition(equipment.definition, profile), profile.paintKit);
                    const bool active = profile.enabled && skin;
                    rail.push_back({RailItem::Equipment, i, equipment.definition, equipment.name,
                        active ? ShortName(*skin) : L"", active, static_cast<std::size_t>(i) == model.Selection(), category, y,
                        active ? RarityColor(skin) : 0u});
                    y += RowH;
                }
            }
            if (rail.size() == start + 1) { rail.pop_back(); y -= GroupH; } // grupo vazio nesta equipe
            else if (collapsed[category]) {
                // Recolhido: so o titulo; o nome da skin escolhida no grupo fica ao lado dele.
                for (std::size_t i = start + 1; i < rail.size(); ++i)
                    if (rail[i].selected) { rail[start].detail = rail[i].name; rail[start].selected = true; }
                rail.resize(start + 1);
                y = rail[start].y + GroupH + 2;
            } else y += 6;
        }
        railMax = std::max(0.0f, y + 6 - (H - TitleH));
        if (revealRail) {
            revealRail = false;
            for (const auto& item : rail)
                if (item.selected) {
                    const float viewport = H - TitleH;
                    if (item.y < railScroll) railScroll = item.y - GroupH;
                    else if (item.y + RowH > railScroll + viewport) railScroll = item.y + RowH + 12 - viewport;
                    break;
                }
        }
        railScroll = std::clamp(railScroll, 0.0f, railMax);
    }
    void DrawRail() {
        using namespace Layout;
        if (!Begin(Section::Rail)) return;
        BuildRail();
        Fill({0, TitleH, RailW, H - TitleH}, Palette::Rail);
        Fill({RailW - 1, TitleH, 1, H - TitleH}, Palette::Border);
        const RectF viewport(0, TitleH, RailW, H - TitleH);
        const auto outside = g->Save();
        g->SetClip(viewport, CombineModeIntersect);
        auto& header = GetFont(Face::Display, 12);
        auto& name = GetFont(Face::Sans, 13);
        auto& selectedName = GetFont(Face::Semibold, 13);
        auto& detail = GetFont(Face::Sans, 11.5f);
        for (std::size_t i = 0; i < rail.size(); ++i) {
            const auto& item = rail[i];
            const float top = TitleH + item.y - railScroll;
            if (item.type == RailItem::Header) {
                const RectF bar(8, top + 3, RailW - 16, GroupH - 4);
                if (bar.GetBottom() < viewport.Y || bar.Y > viewport.GetBottom()) continue;
                RectF clippedBar = bar;
                if (clippedBar.Intersect(viewport)) Mark(clippedBar, Hit::RailItem, static_cast<int>(i));
                if (!Sees(bar)) continue;
                const bool hot = IsHot(Hit::RailItem, static_cast<int>(i));
                const bool closed = collapsed[static_cast<std::size_t>(item.category)];
                if (hot) Round(bar, 5, Palette::Hover);
                const unsigned ink = hot ? Palette::Text : closed ? Palette::Muted : Palette::Faint;
                // Seta: para baixo = aberto, para a direita = recolhido.
                Pen chevron(Rgb(ink), 1.5f);
                chevron.SetStartCap(LineCapRound); chevron.SetEndCap(LineCapRound); chevron.SetLineJoin(LineJoinRound);
                const float cx = bar.X + 11, cy = bar.Y + bar.Height / 2;
                const PointF open[3] = {{cx - 4, cy - 2}, {cx, cy + 2}, {cx + 4, cy - 2}};
                const PointF shut[3] = {{cx - 2, cy - 4}, {cx + 2, cy}, {cx - 2, cy + 4}};
                g->DrawLines(&chevron, closed ? shut : open, 3);
                const float nameW = TextWidth(item.name, header) + 2;
                Text(item.name, header, ink, {bar.X + 22, bar.Y, nameW, bar.Height});
                // Recolhido com o item escolhido dentro: mostra qual e, para nao se perder.
                if (closed && !item.detail.empty())
                    Text(item.detail, detail, Palette::Muted, {bar.X + 30 + nameW, bar.Y, bar.GetRight() - 8 - (bar.X + 30 + nameW), bar.Height},
                        StringAlignmentFar);
                continue;
            }
            const RectF row(8, top, RailW - 16, RowH);
            if (row.GetBottom() < viewport.Y || row.Y > viewport.GetBottom()) continue;
            RectF clipped = row;
            if (clipped.Intersect(viewport)) Mark(clipped, Hit::RailItem, static_cast<int>(i));
            if (!Sees(row)) continue;
            const bool hot = IsHot(Hit::RailItem, static_cast<int>(i));
            if (item.selected) Round(row, 5, Palette::Raised);
            else if (hot) Round(row, 5, Palette::Hover);
            if (item.selected) Fill({row.X, row.Y + 7, 2, row.Height - 14}, Palette::Accent);
            const float detailW = item.detail.empty() ? 0.0f : std::min(TextWidth(item.detail, detail) + 2, 96.0f);
            Text(item.name, item.selected ? selectedName : name, item.selected || hot ? Palette::Text : Palette::Muted,
                {row.X + 12, row.Y, row.Width - 22 - detailW, row.Height});
            if (detailW > 0)
                Text(item.detail, detail, item.active ? (item.rarity ? item.rarity : Palette::Muted) : Palette::Faint,
                    {row.GetRight() - 8 - detailW, row.Y, detailW, row.Height}, StringAlignmentFar);
        }
        g->Restore(outside);
        if (railMax > 0) {
            const float track = viewport.Height - 8;
            const float height = std::max(30.0f, track * viewport.Height / (viewport.Height + railMax));
            railThumbTravel = track - height;
            railThumbY = TitleH + 4 + railThumbTravel * railScroll / railMax;
            const bool active = IsHot(Hit::RailThumb) || drag == Hit::RailThumb;
            Round({RailW - 8, railThumbY, 4, height}, 2, active ? Palette::DotIdle : Palette::Scroll);
            Mark({RailW - 12, railThumbY, 10, height}, Hit::RailThumb);
        }
    }
    // Centro (logico) da primeira arma de um grupo, rolando a lista ate ela; 0 se nao houver.
    LPARAM RevealCategory(int category) {
        using namespace Layout;
        collapsed[static_cast<std::size_t>(category)] = false; // automacao precisa dos itens visiveis
        BuildRail();
        for (const auto& item : rail) {
            if (item.category != category || item.type == RailItem::Header) continue;
            const float viewport = H - TitleH;
            if (item.y < railScroll || item.y + RowH > railScroll + viewport)
                railScroll = std::clamp(item.y - GroupH, 0.0f, railMax);
            const float y = TitleH + item.y - railScroll + RowH / 2;
            return MAKELONG(static_cast<WORD>(RailW / 2), static_cast<WORD>(y));
        }
        return 0;
    }

    // ---- grade do meio: busca, titulo e skins (ou adesivos/ceus) -----------
    void DrawSearch() {
        using namespace Layout;
        const RectF search(CatalogX + 16, SearchY, CatalogW - 32, SearchH);
        if (Sees(search)) {
            Round(search, 6, Palette::Inset, model.Query().empty() ? Palette::Border : Palette::Faint);
            Pen lens(Rgb(Palette::Muted), 1.6f);
            lens.SetStartCap(LineCapRound); lens.SetEndCap(LineCapRound);
            g->DrawEllipse(&lens, search.X + 11.8f, search.Y + 11.8f, 8.4f, 8.4f);
            g->DrawLine(&lens, search.X + 19.2f, search.Y + 19.2f, search.X + 22.5f, search.Y + 22.5f);
            auto& body = GetFont(Face::Sans, 13);
            const RectF field(search.X + 32, search.Y, search.Width - 42, search.Height);
            if (model.Query().empty()) {
                const std::wstring hint = skyPicker ? L"Escolha um céu" : stickerSlot >= 0 ? L"Buscar adesivo" :
                    keychainPicker ? L"Buscar chaveiro" :
                    L"Buscar skin de " + CurrentName();
                Text(hint, body, Palette::Faint, field);
            } else {
                Text(model.Query(), body, Palette::Text, field);
                if (editing == Field::None) Fill({field.X + std::min(TextWidth(model.Query(), body), field.Width) + 1, search.Y + 8, 1, 18}, Palette::Text);
            }
        }
        Mark(search, Hit::Search);
    }
    std::wstring CurrentName() const {
        const bool knife = model.Slot() == KnifeSlot || model.Slot() == GloveSlot;
        return knife ? ModelLabel(model.Draft().knifeDefinition) : std::wstring(model.Current().name);
    }
    void DrawCard(const cs2::CatalogSkin& skin, const RectF& card, bool selected, bool hot, bool applied, bool& complete) {
        using namespace Layout;
        Round(card, 6, selected ? Palette::Raised : hot ? Palette::Hover : Palette::Plate, Palette::None);
        // Luz da raridade subindo do chao do cartao, por tras da arma.
        if (const auto* rarity = FindRarity(skin.weapon, skin.paint)) {
            const RectF glow(card.X, card.Y + 26, card.Width, 50);
            LinearGradientBrush wash(glow, Rgba(rarity->color, 0), Rgba(rarity->color, selected || hot ? 60 : 30), LinearGradientModeVertical);
            g->FillRectangle(&wash, RectF(glow.X, glow.Y + 1, glow.Width, glow.Height - 1));
            Fill({card.X, card.Y + 76, card.Width, 2}, rarity->color);
        }
        if (selected) { // contorno de 2 px: a selecao e o unico branco forte da grade
            Round(card, 6, Palette::None, Palette::Accent);
            Round({card.X + 1, card.Y + 1, card.Width - 2, card.Height - 2}, 5, Palette::None, Palette::Accent);
        }
        const RectF picture(card.X + 8, card.Y + 6, CardW - 16, 64);
        Bitmap* image = nullptr;
        const auto state = Thumbnail(skin.weapon, skin.paint, false, image);
        complete = state != ThumbState::Pending;
        if (state == ThumbState::Ready) Picture(image, picture);
        else if (state == ThumbState::Missing) Text(L"sem imagem", GetFont(Face::Sans, 11), Palette::Faint, picture, StringAlignmentCenter);
        Text(ShortName(skin), GetFont(selected ? Face::Semibold : Face::Sans, 12), selected || hot ? Palette::Text : Palette::Muted,
            {card.X + 9, card.Y + 81, CardW - 18 - (applied ? 14.0f : 0.0f), 18});
        if (applied) Dot(card.GetRight() - 16, card.Y + 87, 7, Palette::Good); // a skin em uso nesta arma
    }
    void DrawCardCached(const cs2::CatalogSkin& skin, const RectF& card, bool selected, bool hot, bool applied) {
        using namespace Layout;
        const auto key = std::make_pair(&skin, (selected ? 1 : 0) | (hot ? 2 : 0) | (applied ? 4 : 0));
        if (const auto* found = tiles.Find(key)) { Blit(found->get(), card.X, card.Y); return; }
        auto tile = std::make_unique<Bitmap>(static_cast<INT>(std::ceil(CardW * scale)), static_cast<INT>(std::ceil(CardH * scale)), PixelFormat32bppPARGB);
        bool complete = true;
        {
            Graphics canvas(tile.get());
            Configure(canvas, scale);
            auto* const screen = g;
            g = &canvas;
            Fill({0, 0, CardW + 1, CardH + 1}, Palette::Window); // fundo opaco: o ClearType precisa dele
            DrawCard(skin, {0, 0, CardW, CardH}, selected, hot, applied, complete);
            g = screen;
        }
        Blit(tile.get(), card.X, card.Y);
        if (!complete) return; // miniatura ainda nao carregada: nao guarda o cartao incompleto
        tiles.Insert(key, std::move(tile));
    }
    void RefreshVisible() {
        if (visibleValid && visibleDefinition == model.CatalogDefinition() && visibleQuery == model.Query()) return;
        visible = model.Skins();
        visibleTotal = model.CatalogCount();
        visibleDefinition = model.CatalogDefinition();
        visibleQuery = model.Query();
        visibleValid = true;
    }
    void Heading(const std::wstring& title, const std::wstring& detail, Hit back = Hit::None) {
        using namespace Layout;
        if (!Sees({CatalogX, HeadingY, CatalogW, 24})) { if (back != Hit::None) Mark({InspectorX - 16 - 120, HeadingY - 3, 120, 26}, back); return; }
        auto& heading = GetFont(Face::Condensed, 19);
        Text(title, heading, Palette::Text, {GridX, HeadingY - 2, 300, 24});
        Text(detail, GetFont(Face::Mono, 13), Palette::Faint, {GridX + std::min(TextWidth(title, heading), 300.0f) + 10, HeadingY, 220, 22});
        if (back != Hit::None) {
            const RectF button(InspectorX - 16 - 120, HeadingY - 3, 120, 26);
            Round(button, 6, IsHot(back) ? Palette::Key : Palette::Plate, Palette::BorderStrong);
            Text(L"Voltar às skins", GetFont(Face::Sans, 12), Palette::Text, button, StringAlignmentCenter);
            Mark(button, back);
        }
    }
    // Barra de rolagem da grade do meio.
    void GridScrollbar(const RectF& viewport, float content) {
        using namespace Layout;
        if (scrollMax <= 0) return;
        const float track = viewport.Height - 4;
        const float height = std::max(30.0f, track * viewport.Height / content);
        thumbTravel = track - height;
        thumbY = GridTop + 2 + thumbTravel * scroll / scrollMax;
        const bool active = IsHot(Hit::ScrollThumb) || drag == Hit::ScrollThumb;
        Round({InspectorX - 9, thumbY, 4, height}, 2, active ? Palette::DotIdle : Palette::Scroll);
        Mark({InspectorX - 12, thumbY, 10, height}, Hit::ScrollThumb);
    }
    void DrawCatalog() {
        using namespace Layout;
        if (!Begin(Section::Catalog)) return;
        Fill({CatalogX, TitleH, CatalogW, H - TitleH}, Palette::Window);
        DrawSearch();
        if (skyPicker && skyGet && skySet) { DrawSkyCatalog(); return; }
        if (stickerSlot >= 0 && model.SupportsStickers()) { DrawStickerCatalog(); return; }
        if (keychainPicker && model.SupportsKeychain()) { DrawKeychainCatalog(); return; }
        RefreshVisible();
        Heading(CurrentName(), visible.size() == visibleTotal ? std::to_wstring(visibleTotal) + L" skins"
            : std::to_wstring(visible.size()) + L" de " + std::to_wstring(visibleTotal));
        const RectF viewport(CatalogX, GridTop, CatalogW, H - GridTop);
        const int rows = static_cast<int>((visible.size() + Columns - 1) / Columns);
        const float content = 2 + rows * CardH + std::max(rows - 1, 0) * CardGap + 18;
        scrollMax = std::max(0.0f, content - viewport.Height);
        const auto* current = model.Skin();
        if (reveal) {
            reveal = false;
            const auto found = std::find(visible.begin(), visible.end(), current);
            if (found != visible.end()) {
                const float top = 2 + static_cast<int>((found - visible.begin()) / Columns) * (CardH + CardGap);
                if (top < scroll) scroll = top - 2;
                else if (top + CardH > scroll + viewport.Height) scroll = top + CardH + 18 - viewport.Height;
            }
        }
        scroll = std::clamp(scroll, 0.0f, scrollMax);
        const auto outside = g->Save();
        g->SetClip(viewport, CombineModeIntersect);
        for (int i = 0; i < static_cast<int>(visible.size()); ++i) {
            const auto& skin = *visible[i];
            const RectF card(GridX + (i % Columns) * (CardW + CardGap), GridTop + 2 + (i / Columns) * (CardH + CardGap) - scroll, CardW, CardH);
            if (card.GetBottom() < viewport.Y || card.Y > viewport.GetBottom()) continue;
            RectF clipped = card;
            if (clipped.Intersect(viewport)) Mark(clipped, Hit::Skin, i);
            if (!Sees(card)) continue;
            DrawCardCached(skin, card, current == &skin && model.Draft().enabled, IsHot(Hit::Skin, i), model.Applied(skin));
        }
        g->Restore(outside);
        if (visible.empty())
            Text(L"Nenhuma skin com esse nome.", GetFont(Face::Sans, 13), Palette::Muted, {CatalogX, GridTop + 48, CatalogW, 20}, StringAlignmentCenter);
        GridScrollbar(viewport, content);
    }
    // Seletor de adesivos: a grade lista os adesivos do jogo para o slot aberto.
    void DrawStickerCatalog() {
        using namespace Layout;
        if (!stickerValid || stickerQuery != model.Query()) {
            stickerVisible = MenuModel::Stickers(model.Query());
            stickerQuery = model.Query();
            stickerValid = true;
        }
        const auto current = model.Draft().stickers[static_cast<std::size_t>(stickerSlot)];
        Heading(L"Adesivo do slot " + std::to_wstring(stickerSlot + 1), model.Query().empty()
            ? std::to_wstring(std::size(cs2::StickerCatalog)) + L" adesivos" : std::to_wstring(stickerVisible.size()) + L" encontrados",
            Hit::StickerBack);
        const RectF viewport(CatalogX, GridTop, CatalogW, H - GridTop);
        const int total = static_cast<int>(stickerVisible.size()) + 1; // + "Nenhum"
        const int rows = (total + Columns - 1) / Columns;
        const float content = 2 + rows * StickerCardH + std::max(rows - 1, 0) * CardGap + 18;
        scrollMax = std::max(0.0f, content - viewport.Height);
        scroll = std::clamp(scroll, 0.0f, scrollMax);
        // So as linhas visiveis: a lista completa tem mais de 12 mil adesivos.
        const int firstRow = static_cast<int>(scroll / (StickerCardH + CardGap));
        const int lastRow = static_cast<int>((scroll + viewport.Height) / (StickerCardH + CardGap)) + 1;
        const auto outside = g->Save();
        g->SetClip(viewport, CombineModeIntersect);
        auto& nameFont = GetFont(Face::Sans, 11.5f);
        for (int i = firstRow * Columns; i < std::min(total, (lastRow + 1) * Columns); ++i) {
            const RectF card(GridX + (i % Columns) * (CardW + CardGap),
                GridTop + 2 + (i / Columns) * (StickerCardH + CardGap) - scroll, CardW, StickerCardH);
            RectF clipped = card;
            if (!clipped.Intersect(viewport)) continue;
            Mark(clipped, Hit::Sticker, i);
            if (!Sees(card)) continue;
            const auto* sticker = i == 0 ? nullptr : stickerVisible[static_cast<std::size_t>(i - 1)];
            const bool selected = sticker ? sticker->id == current : current == 0;
            Round(card, 6, selected ? Palette::Raised : IsHot(Hit::Sticker, i) ? Palette::Hover : Palette::Plate,
                selected ? Palette::Accent : Palette::Border);
            if (!sticker) {
                Text(L"Nenhum", GetFont(Face::Display, 13.5f), Palette::Text, {card.X + 10, card.Y + 12, card.Width - 20, 18});
                Text(L"esvazia o slot", GetFont(Face::Sans, 11), Palette::Muted, {card.X + 10, card.Y + 32, card.Width - 20, 18});
                continue;
            }
            auto nameBox = RectF(card.X + 8, card.Y + 6, card.Width - 16, card.Height - 14);
            if (auto* artwork = StickerImage(sticker->id)) {
                g->DrawImage(artwork, RectF(nameBox.X, card.Y + 14, 34, 34));
                nameBox.X += 40;
                nameBox.Width -= 40;
            }
            Text(sticker->name, nameFont, Palette::Text, nameBox, StringAlignmentNear, true);
            const auto state = g->Save();
            g->SetClip(RectF(card.X, card.GetBottom() - 3, card.Width, 3), CombineModeIntersect);
            Round(card, 6, sticker->color);
            g->Restore(state);
        }
        g->Restore(outside);
        GridScrollbar(viewport, content);
    }
    // Seletor de chaveiros (charms): o primeiro cartao remove o chaveiro da arma.
    void DrawKeychainCatalog() {
        using namespace Layout;
        if (!keychainValid || keychainQuery != model.Query()) {
            keychainVisible = MenuModel::Keychains(model.Query());
            keychainQuery = model.Query();
            keychainValid = true;
        }
        const auto current = model.Draft().keychain.id;
        Heading(L"Chaveiro", model.Query().empty()
            ? std::to_wstring(std::size(cs2::KeychainCatalog)) + L" chaveiros" : std::to_wstring(keychainVisible.size()) + L" encontrados",
            Hit::KeychainBack);
        const RectF viewport(CatalogX, GridTop, CatalogW, H - GridTop);
        const int total = static_cast<int>(keychainVisible.size()) + 1; // + "Nenhum"
        const int rows = (total + Columns - 1) / Columns;
        const float content = 2 + rows * StickerCardH + std::max(rows - 1, 0) * CardGap + 18;
        scrollMax = std::max(0.0f, content - viewport.Height);
        scroll = std::clamp(scroll, 0.0f, scrollMax);
        const auto outside = g->Save();
        g->SetClip(viewport, CombineModeIntersect);
        auto& nameFont = GetFont(Face::Sans, 11.5f);
        for (int i = 0; i < total; ++i) {
            const RectF card(GridX + (i % Columns) * (CardW + CardGap),
                GridTop + 2 + (i / Columns) * (StickerCardH + CardGap) - scroll, CardW, StickerCardH);
            RectF clipped = card;
            if (!clipped.Intersect(viewport)) continue;
            Mark(clipped, Hit::Keychain, i);
            if (!Sees(card)) continue;
            const auto* keychain = i == 0 ? nullptr : keychainVisible[static_cast<std::size_t>(i - 1)];
            const bool selected = keychain ? keychain->id == current : current == 0;
            Round(card, 6, selected ? Palette::Raised : IsHot(Hit::Keychain, i) ? Palette::Hover : Palette::Plate,
                selected ? Palette::Accent : Palette::Border);
            if (!keychain) {
                Text(L"Nenhum", GetFont(Face::Display, 13.5f), Palette::Text, {card.X + 10, card.Y + 12, card.Width - 20, 18});
                Text(L"tira o chaveiro", GetFont(Face::Sans, 11), Palette::Muted, {card.X + 10, card.Y + 32, card.Width - 20, 18});
                continue;
            }
            auto nameBox = RectF(card.X + 8, card.Y + 6, card.Width - 16, card.Height - 14);
            if (auto* artwork = KeychainImage(keychain->id)) {
                g->DrawImage(artwork, RectF(nameBox.X, card.Y + 14, 34, 34));
                nameBox.X += 40;
                nameBox.Width -= 40;
            }
            Text(keychain->name, nameFont, Palette::Text, nameBox, StringAlignmentNear, true);
            const auto state = g->Save();
            g->SetClip(RectF(card.X, card.GetBottom() - 3, card.Width, 3), CombineModeIntersect);
            Round(card, 6, keychain->color);
            g->Restore(state);
        }
        g->Restore(outside);
        GridScrollbar(viewport, content);
    }
    // Seletor de ceu: o primeiro cartao e o ceu do proprio mapa.
    void DrawSkyCatalog() {
        using namespace Layout;
        const auto current = skyGet ? skyGet() : 0;
        const auto* chosen = cs2::FindSky(current);
        Heading(L"Céu do mapa", chosen ? chosen->name : L"original", Hit::SkyBack);
        const RectF viewport(CatalogX, GridTop, CatalogW, H - GridTop);
        const int total = static_cast<int>(cs2::SkyCount) + 1;
        const int rows = (total + Columns - 1) / Columns;
        const float content = 2 + rows * StickerCardH + std::max(rows - 1, 0) * CardGap + 18;
        scrollMax = std::max(0.0f, content - viewport.Height);
        scroll = std::clamp(scroll, 0.0f, scrollMax);
        const auto outside = g->Save();
        g->SetClip(viewport, CombineModeIntersect);
        for (int i = 0; i < total; ++i) {
            const RectF card(GridX + (i % Columns) * (CardW + CardGap),
                GridTop + 2 + (i / Columns) * (StickerCardH + CardGap) - scroll, CardW, StickerCardH);
            RectF clipped = card;
            if (!clipped.Intersect(viewport)) continue;
            Mark(clipped, Hit::Sky, i);
            if (!Sees(card)) continue;
            const auto* sky = i == 0 ? nullptr : &cs2::SkyCatalog[static_cast<std::size_t>(i - 1)];
            const bool selected = sky ? sky->id == current : current == 0;
            Round(card, 6, selected ? Palette::Raised : IsHot(Hit::Sky, i) ? Palette::Hover : Palette::Plate,
                selected ? Palette::Accent : Palette::Border);
            Text(sky ? sky->name : L"Original do mapa", GetFont(Face::Display, 13.5f), Palette::Text,
                {card.X + 10, card.Y + 8, card.Width - 20, card.Height - 16}, StringAlignmentNear, true);
        }
        g->Restore(outside);
        GridScrollbar(viewport, content);
    }

    // ---- ajustes da skin escolhida -----------------------------------------
    void DrawInspector() {
        using namespace Layout;
        if (!Begin(Section::Inspector)) return;
        Fill({InspectorX, TitleH, W - InspectorX, H - TitleH}, Palette::Panel);
        Fill({InspectorX, TitleH, 1, H - TitleH}, Palette::Border);
        const auto& draft = model.Draft();
        const auto* skin = draft.enabled ? model.Skin() : nullptr;
        auto& body = GetFont(Face::Sans, 13);
        const RectF preview(IX, PreviewY, IW, PreviewH);
        DrawStage(preview, skin);
        if (!skin) {
            Text(CurrentName(), GetFont(Face::Condensed, 26), Palette::Text, {IX, HeadY, IW, 32});
            Text(L"Escolha uma skin na lista do meio. Ela já entra no jogo, sem botão para confirmar.",
                body, Palette::Muted, {IX, HeadY + 36, IW, 60}, StringAlignmentNear, true);
            DrawStatus();
            return;
        }
        if (Sees(preview)) {
            Bitmap* picture = nullptr;
            if (Thumbnail(skin->weapon, skin->paint, true, picture) == ThumbState::Ready) Picture(picture, preview);
            else Text(L"sem imagem", GetFont(Face::Sans, 12), Palette::Faint, preview, StringAlignmentCenter);
        }
        const auto* rarity = FindRarity(skin->weapon, skin->paint);
        if (Sees({IX, HeadY, IW, 50})) {
            auto& smallFont = GetFont(Face::Sans, 12.5f);
            Text(CurrentName(), smallFont, Palette::Muted, {IX, HeadY, IW, 16});
            if (rarity) Text(rarity->name, GetFont(Face::Semibold, 12.5f), rarity->color, {IX, HeadY, IW, 16}, StringAlignmentFar);
            Text(ShortName(*skin), GetFont(Face::Condensed, 27), Palette::Text, {IX, HeadY + 17, IW, 34});
        }
        DrawStatus();
        if (IsAgentSlot(model.Slot())) {
            Text(L"Agentes não têm desgaste nem padrão. Vale para a equipe deste slot.",
                body, Palette::Muted, {IX, WearLabelY, IW, 40}, StringAlignmentNear, true);
        } else {
            DrawWear(*skin);
            DrawSeed();
            if (model.SupportsStatTrak()) DrawStatTrak();
            if (model.SupportsStickers()) DrawStickers();
            if (model.SupportsStickerPlacement()) DrawStickerPlacement();
            if (model.SupportsKeychain()) { DrawKeychain(); DrawKeychainPlacement(); }
        }
        const RectF remove(IX, RemoveY, 112, 30);
        if (Sees(remove)) {
            Round(remove, 6, IsHot(Hit::Remove) ? Palette::Key : Palette::Panel, IsHot(Hit::Remove) ? Palette::Faint : Palette::BorderStrong);
            Text(L"Remover skin", GetFont(Face::Sans, 12.5f), IsHot(Hit::Remove) ? Palette::Text : Palette::Muted, remove, StringAlignmentCenter);
        }
        Mark(remove, Hit::Remove);
    }
    // Palco da previa: a arma sobre um foco de luz na cor da raridade.
    void DrawStage(const RectF& stage, const cs2::CatalogSkin* skin) {
        if (!Sees(stage)) return;
        Round(stage, 10, Palette::Inset, Palette::Border);
        const unsigned color = RarityColor(skin);
        if (!color) return;
        GraphicsPath spot;
        spot.AddEllipse(stage.X - stage.Width * 0.1f, stage.Y + stage.Height * 0.18f, stage.Width * 1.2f, stage.Height * 1.25f);
        PathGradientBrush light(&spot);
        light.SetCenterPoint(PointF(stage.X + stage.Width / 2, stage.GetBottom() - 4));
        light.SetCenterColor(Rgba(color, 110));
        Color edge = Rgba(color, 0);
        INT count = 1;
        light.SetSurroundColors(&edge, &count);
        const auto state = g->Save();
        g->SetClip(RectF(stage.X + 1, stage.Y + 1, stage.Width - 2, stage.Height - 2), CombineModeIntersect);
        g->FillPath(&light, &spot);
        g->Restore(state);
        Fill({stage.X + 10, stage.GetBottom() - 2, stage.Width - 20, 2}, color); // linha do chao
    }
    // Estado do jogo, discreto, no topo do painel (verde = ja esta na arma).
    void DrawStatus() {
        using namespace Layout;
        if (status.empty() || !Sees({IX, PreviewY + 8, IW, 20})) return;
        const bool good = status.rfind(L"Aplicad", 0) == 0;
        auto& font = GetFont(Face::Sans, 11.5f);
        const float width = std::min(TextWidth(status, font) + 26, IW - 16);
        const RectF chip(IX + IW - 8 - width, PreviewY + 8, width, 20);
        Round(chip, 10, Palette::Inset, Palette::BorderStrong);
        Dot(chip.X + 8, chip.Y + 6.5f, 7, good ? Palette::Good : model.Stopped() ? Palette::Faint : Palette::DotIdle);
        Text(status, font, good ? Palette::Text : Palette::Muted, {chip.X + 19, chip.Y, chip.Width - 23, chip.Height});
    }
    // Desgaste: o slider cobre so a faixa da skin; abaixo dele, as condicoes do jogo
    // ocupam a largura real que tem dentro dessa faixa (nao cinco colunas iguais).
    void DrawWear(const cs2::CatalogSkin& skin) {
        using namespace Layout;
        const auto& draft = model.Draft();
        if (Sees({IX, WearLabelY, IW, 18})) {
            Label(L"Desgaste", WearLabelY);
            auto& number = GetFont(Face::Display, 15);
            const std::wstring value = Fixed(draft.wear, 3);
            const float numberW = TextWidth(value, number);
            Text(value, number, Palette::Text, {IX + IW - numberW - 2, WearLabelY - 2, numberW + 2, 20});
            for (int i = 0; i < 5; ++i)
                if (ConditionHolds(Conditions[i], draft.wear))
                    Text(ConditionNames[i], GetFont(Face::Sans, 12), Palette::Muted, {IX + 90, WearLabelY, IW - 90 - numberW - 10, 18}, StringAlignmentFar);
        }
        const float range = skin.maxWear - skin.minWear;
        const auto at = [&](float wear) { // x do centro do botao para um valor de desgaste
            const float t = range > 0 ? std::clamp((wear - skin.minWear) / range, 0.0f, 1.0f) : 0.0f;
            return IX + SliderKnob / 2 + t * (IW - SliderKnob);
        };
        const float knobX = at(draft.wear);
        const bool active = IsHot(Hit::Slider) || drag == Hit::Slider;
        if (Sees({IX, SliderY - 4, IW, SliderKnob + 8})) {
            Round({IX, SliderY + 5, IW, 4}, 2, Palette::BorderStrong);
            Round({IX, SliderY + 5, knobX - IX, 4}, 2, Palette::Accent);
            Round({knobX - 3, SliderY - 3, 6, SliderKnob + 6}, 3, active ? Palette::AccentHover : Palette::Accent); // agulha
        }
        Mark({IX, SliderY - 4, IW, SliderKnob + 8}, Hit::Slider);
        auto& label = GetFont(Face::Display, 11.5f);
        for (int i = 0; i < 5; ++i) {
            const auto& condition = Conditions[i];
            if (!ConditionAvailable(condition, skin)) continue;
            const float left = i == 0 || condition.low <= skin.minWear ? IX : at(condition.low);
            const float right = condition.high >= skin.maxWear ? IX + IW : at(condition.high);
            const RectF cell(left, ConditionY, std::max(right - left, 1.0f), 20);
            const bool current = ConditionHolds(condition, draft.wear), hot = IsHot(Hit::Condition, i);
            if (Sees(cell)) {
                Fill({cell.X + (left > IX ? 1.0f : 0.0f), cell.Y, cell.Width - (left > IX ? 1.0f : 0.0f), 3},
                    current ? Palette::Accent : hot ? Palette::Faint : Palette::BorderStrong);
                if (cell.Width >= TextWidth(condition.shortName, label) + 4)
                    Text(condition.shortName, label, current ? Palette::Text : hot ? Palette::Muted : Palette::Faint,
                        {cell.X, cell.Y + 5, cell.Width, 15}, StringAlignmentCenter);
            }
            Mark(cell, Hit::Condition, i);
        }
    }
    void DrawSeed() {
        using namespace Layout;
        const auto& draft = model.Draft();
        const RectF minus(IX, SeedY, SeedH, SeedH);
        const RectF random(IX + IW - SeedH, SeedY, SeedH, SeedH);
        const RectF plus(random.X - 6 - SeedH, SeedY, SeedH, SeedH);
        const RectF field(minus.GetRight() + 6, SeedY, plus.X - 6 - minus.GetRight() - 6, SeedH);
        if (Sees({IX, SeedLabelY, IW, SeedY + SeedH - SeedLabelY})) {
            Label(L"Padrão", SeedLabelY);
            Square(minus, Hit::SeedMinus, 0); PlusMinus(minus, false);
            Square(plus, Hit::SeedPlus, 0); PlusMinus(plus, true);
            NumberField(field, Field::Seed, Hit::SeedField, std::to_wstring(draft.seed), true);
            Square(random, Hit::SeedRandom, 0);
            for (int i = 0; i < 5; ++i) { // dado: cinco pontos
                static const float pips[5][2] = {{-5, -5}, {5, -5}, {0, 0}, {-5, 5}, {5, 5}};
                Dot(random.X + random.Width / 2 + pips[i][0] - 1.5f, random.Y + random.Height / 2 + pips[i][1] - 1.5f, 3, Palette::Muted);
            }
        }
        Mark(minus, Hit::SeedMinus); Mark(field, Hit::SeedField); Mark(plus, Hit::SeedPlus); Mark(random, Hit::SeedRandom);
    }
    // StatTrak: interruptor e o numero do contador (so nas skins que existem em StatTrak).
    void DrawStatTrak() {
        using namespace Layout;
        const auto& draft = model.Draft();
        const bool available = model.SkinHasStatTrak();
        const bool on = available && draft.statTrak >= 0;
        const RectF switchBox(IX, StatY + 6, 40, 20);
        const RectF toggle(IX, StatY, 170, SeedH);
        const RectF field(IX + IW - 120, StatY, 120, SeedH);
        if (Sees({IX, StatY, IW, SeedH})) {
            Switch(switchBox, on, available);
            Text(available ? L"StatTrak™" : L"Sem StatTrak™ nesta skin", GetFont(on ? Face::Display : Face::Sans, 13.5f),
                on ? Palette::StatTrak : available ? Palette::Muted : Palette::Faint, {switchBox.GetRight() + 10, StatY, 180, SeedH});
            if (on) NumberField(field, Field::StatTrak, Hit::StatField, std::to_wstring(draft.statTrak), true);
        }
        if (available) Mark(toggle, Hit::StatToggle);
        if (on) Mark(field, Hit::StatField);
    }
    // Adesivos: cinco slots com a arte do adesivo; clicar abre o seletor na grade do meio.
    void DrawStickers() {
        using namespace Layout;
        const auto& draft = model.Draft();
        const float gap = (IW - 5 * StickerTile) / 4;
        if (Sees({IX, StickerLabelY, IW, 16})) Label(L"Adesivos", StickerLabelY);
        const bool visibleRow = Sees({IX, StickerY, IW, StickerTile});
        for (int slot = 0; slot < static_cast<int>(draft.stickers.size()); ++slot) {
            const RectF tile(IX + slot * (StickerTile + gap), StickerY, StickerTile, StickerTile);
            const auto* sticker = cs2::FindSticker(draft.stickers[slot]);
            const RectF clear(tile.GetRight() - 15, tile.Y + 1, 14, 14);
            if (visibleRow) {
                const bool selected = stickerSlot == slot;
                Round(tile, 6, selected ? Palette::Raised : IsHot(Hit::StickerSlot, slot) ? Palette::Hover : Palette::Inset,
                    selected ? Palette::Accent : Palette::BorderStrong, !sticker && !selected);
                if (sticker) {
                    if (auto* artwork = StickerImage(sticker->id)) g->DrawImage(artwork, RectF(tile.X + 7, tile.Y + 7, tile.Width - 14, tile.Height - 14));
                    else Text(sticker->name, GetFont(Face::Sans, 9.5f), Palette::Text, {tile.X + 4, tile.Y + 4, tile.Width - 8, tile.Height - 8},
                        StringAlignmentCenter, true);
                    if (IsHot(Hit::StickerSlot, slot) || IsHot(Hit::StickerClear, slot)) {
                        Dot(clear.X, clear.Y, 14, Palette::Window);
                        Cross(clear, IsHot(Hit::StickerClear, slot) ? Palette::Text : Palette::Muted, 3);
                    }
                } else {
                    PlusMinus(tile, true);
                    // Slot sem posicao propria no modelo desta arma: posicao livre.
                    if (model.StickerSlotFree(static_cast<std::size_t>(slot)))
                        Text(L"livre", GetFont(Face::Sans, 9.5f), Palette::Faint, {tile.X, tile.GetBottom() - 15, tile.Width, 12}, StringAlignmentCenter);
                }
            }
            Mark(tile, Hit::StickerSlot, slot);
            if (sticker) Mark(clear, Hit::StickerClear, slot);
        }
    }
    // Posicao do adesivo do slot aberto (so AK): aparece so com um slot com adesivo aberto.
    void DrawStickerPlacement() {
        using namespace Layout;
        const auto& draft = model.Draft();
        if (stickerSlot < 0 || stickerSlot >= static_cast<int>(draft.stickers.size()) ||
            !draft.stickers[static_cast<std::size_t>(stickerSlot)]) return;
        static constexpr const wchar_t* labels[MoveCount] = {L"◀", L"▶", L"▲", L"▼", L"↺", L"↻", L"Centro"};
        const float centerW = 64, gap = 5;
        const float buttonW = (IW - centerW - 6 * gap - 8) / 6;
        float x = IX;
        for (int i = 0; i < MoveCount; ++i) {
            const float width = i == MoveReset ? centerW : buttonW;
            const RectF box(x, PlacementY, width, PlacementH);
            if (Sees(box)) {
                Round(box, 6, IsHot(Hit::StickerMove, i) ? Palette::Key : Palette::Plate, Palette::BorderStrong);
                Text(labels[i], GetFont(Face::Sans, i == MoveReset ? 11.5f : 13), Palette::Text, box, StringAlignmentCenter);
            }
            Mark(box, Hit::StickerMove, i);
            x += width + gap + (i == MoveDown ? 8.0f : 0.0f);
        }
        if (Sees({IX, ReadoutY, IW, 16})) {
            const auto& placement = draft.placements[static_cast<std::size_t>(stickerSlot)];
            wchar_t text[96]{};
            // Slot sem marcacao no modelo: a posicao vem do slot ancora mais o deslocamento.
            const auto anchor = cs2::StickerAnchor(model.Markup(), static_cast<std::size_t>(stickerSlot));
            wchar_t note[24]{};
            if (model.StickerSlotFree(static_cast<std::size_t>(stickerSlot))) swprintf_s(note, L" (livre, base %d)", anchor + 1);
            swprintf_s(text, L"Slot %d%s  x %+.3f  y %+.3f  %+.0f°  Shift: passo maior", stickerSlot + 1, note, placement.x, placement.y, placement.rotation);
            Text(text, GetFont(Face::Mono, 11.5f), Palette::Faint, {IX, ReadoutY, IW, 16});
        }
    }
    // Chaveiro: chip ao lado de "Remover skin"; clicar abre o seletor na grade do meio.
    void DrawKeychain() {
        using namespace Layout;
        const auto& draft = model.Draft();
        const auto* keychain = cs2::FindKeychain(draft.keychain.id);
        const RectF chip(IX + 122, RemoveY, IW - 122, 30);
        const RectF clear(chip.GetRight() - 26, chip.Y + 5, 20, 20);
        if (Sees(chip)) {
            const bool hot = IsHot(Hit::KeychainOpen) || IsHot(Hit::KeychainClear);
            Round(chip, 6, keychainPicker ? Palette::Raised : hot ? Palette::Hover : Palette::Inset,
                keychainPicker ? Palette::Accent : Palette::BorderStrong, !keychain && !keychainPicker);
            auto& font = GetFont(keychain ? Face::Semibold : Face::Sans, 12.5f);
            const RectF label(chip.X + 10, chip.Y, chip.Width - (keychain ? 40.0f : 20.0f), chip.Height);
            if (keychain) {
                Dot(chip.X + 10, chip.Y + 11.5f, 7, keychain->color);
                Text(keychain->name, font, Palette::Text, {label.X + 13, label.Y, label.Width - 13, label.Height});
                if (hot) Cross(clear, IsHot(Hit::KeychainClear) ? Palette::Text : Palette::Muted, 4);
            } else {
                Text(L"+ Chaveiro", font, Palette::Muted, label);
            }
        }
        Mark(chip, Hit::KeychainOpen);
        if (keychain) Mark(clear, Hit::KeychainClear);
    }
    // Posicao do chaveiro (com o seletor de chaveiro aberto e um chaveiro escolhido), na
    // mesma fileira da posicao dos adesivos: ◀ ▶ = ponto vizinho ao longo da arma, ▲ ▼ =
    // ponto acima/abaixo; Padrao = posicao do jogo. Os botoes de giro nao existem aqui.
    void DrawKeychainPlacement() {
        using namespace Layout;
        const auto& keychain = model.Draft().keychain;
        if (!keychainPicker || !keychain.id) return;
        static constexpr const wchar_t* labels[MoveCount] = {L"◀", L"▶", L"▲", L"▼", L"", L"", L"Padrão"};
        const float centerW = 64, gap = 5;
        const float buttonW = (IW - centerW - 6 * gap - 8) / 6;
        float x = IX;
        for (int i = 0; i < MoveCount; ++i) {
            if (i == RotateLeft || i == RotateRight) { x += buttonW + gap; continue; }
            const float width = i == MoveReset ? centerW : buttonW;
            const RectF box(x, PlacementY, width, PlacementH);
            if (Sees(box)) {
                Round(box, 6, IsHot(Hit::KeychainMove, i) ? Palette::Key : Palette::Plate, Palette::BorderStrong);
                Text(labels[i], GetFont(Face::Sans, i == MoveReset ? 11.5f : 13), Palette::Text, box, StringAlignmentCenter);
            }
            Mark(box, Hit::KeychainMove, i);
            x += width + gap + (i == MoveDown ? 8.0f : 0.0f);
        }
        if (Sees({IX, ReadoutY, IW, 16})) {
            wchar_t text[96]{};
            const auto [index, total] = model.KeychainPointIndex();
            if (keychain.DefaultOffset()) swprintf_s(text, L"Chaveiro na posição padrão  (%d pontos na arma)", total);
            else swprintf_s(text, L"Chaveiro no ponto %d de %d  (x %+.1f  z %+.1f)", index + 1, total, keychain.x, keychain.z);
            Text(text, GetFont(Face::Mono, 11.5f), Palette::Faint, {IX, ReadoutY, IW, 16});
        }
    }




    // Redesenha so a area suja no buffer persistente e copia esse retangulo para a tela.
    // ---- painel de Presets -----------------------------------------------------------------
    int PresetIndexOfId(unsigned id) const {
        const auto& all = model.Presets();
        for (std::size_t i = 0; i < all.size(); ++i) if (all[i].id == id) return static_cast<int>(i);
        return -1;
    }
    // Presets que aparecem com o filtro atual (com CT/T escolhido, so os que tem skin dessa equipe).
    std::vector<int> VisiblePresets() const {
        std::vector<int> result;
        const auto& all = model.Presets();
        for (std::size_t i = 0; i < all.size(); ++i)
            if (presetFilter < 0 || !MenuModel::PresetEntries(all[i].preset, presetFilter).empty()) result.push_back(static_cast<int>(i));
        return result;
    }
    void OpenPresetPanel() {
        presetPanel = true;
        skyPicker = false; CloseStickerPicker(); CloseKeychainPicker(); EndSeedEdit(true);
        presetStatus.clear(); presetConfirmDelete = -1; presetListScroll = presetDetailScroll = 0;
    }
    void SavePresetNow() {
        presetStatus = model.SavePreset(presetName);
        const bool ok = presetStatus.rfind(L"Preset salvo", 0) == 0 || presetStatus.rfind(L"Preset atualizado", 0) == 0;
        if (ok) {
            presetName.clear();
            presetSelected = PresetIndexOfId(model.LastSavedPreset());
            presetDetailScroll = 0;
        }
    }
    void EditPresetName(wchar_t character) {
        if (character == 13) SavePresetNow();
        else if (character == 27) presetName.clear();
        else if (character == 8) { if (!presetName.empty()) presetName.pop_back(); }
        else if (character >= 32 && character != 127 && presetName.size() < MaxPresetName) presetName.push_back(character);
    }
    void DrawPresetPanel() {
        using namespace Layout;
        const RectF area(0, TitleH, W, H - TitleH);
        if (!clip.IntersectsWith(area)) return;
        for (const int section : {Section::Rail, Section::Catalog, Section::Inspector}) regions[section].clear();
        marking = &regions[Section::Catalog];
        Fill(area, Palette::Window);
        constexpr float LeftX = 24, LeftW = 400, RightX = 448, RightW = W - 24 - RightX;
        const auto& all = model.Presets();
        const auto visible = VisiblePresets();
        if (presetSelected >= static_cast<int>(all.size())) presetSelected = -1;
        if (std::find(visible.begin(), visible.end(), presetSelected) == visible.end())
            presetSelected = visible.empty() ? -1 : visible.front();

        Text(L"Presets", GetFont(Face::Condensed, 19), Palette::Text, {LeftX, 64, 200, 24});
        Text(L"guarde suas skins com um nome e carregue quando quiser", GetFont(Face::Sans, 12), Palette::Faint, {LeftX + 82, 68, 480, 20});
        const RectF back(W - 24 - 120, 62, 120, 26);
        Round(back, 6, IsHot(Hit::PresetBack) ? Palette::Key : Palette::Plate, Palette::BorderStrong);
        Text(L"Voltar às skins", GetFont(Face::Sans, 12), Palette::Text, back, StringAlignmentCenter);
        Mark(back, Hit::PresetBack);

        // Filtro: todos, so CT ou so T (vale para a lista e para as skins do preset aberto).
        static constexpr const wchar_t* chipNames[3] = {L"Todos", L"CT", L"T"};
        for (int i = 0; i < 3; ++i) {
            const RectF chip(LeftX + i * 78.0f, 100, 70, 28);
            const bool selected = presetFilter + 1 == i;
            const unsigned tint = i == 0 ? Palette::Accent : TeamColor[i - 1];
            if (selected) Round(chip, 14, i == 0 ? Palette::Raised : Mix(Palette::Inset, tint, 0.24f),
                                i == 0 ? Palette::Accent : Mix(Palette::Inset, tint, 0.62f));
            else Round(chip, 14, IsHot(Hit::PresetFilter, i) ? Palette::Hover : Palette::Inset, Palette::Border);
            Text(chipNames[i], GetFont(Face::Semibold, 13),
                selected ? (i == 0 ? Palette::Text : Mix(tint, 0xffffff, 0.55f)) : Palette::Muted, chip, StringAlignmentCenter);
            Mark(chip, Hit::PresetFilter, i);
        }

        // Salvar: nome livre; mesmo nome atualiza o preset.
        Text(L"SALVAR AS SKINS ATUAIS", GetFont(Face::Semibold, 12), Palette::Faint, {LeftX + 2, 148, LeftW, 18});
        const RectF field(LeftX, 170, LeftW - 112, 34), save(LeftX + LeftW - 102, 170, 102, 34);
        Round(field, 6, Palette::Inset, presetName.empty() ? Palette::Border : Palette::Faint);
        auto& body = GetFont(Face::Sans, 13);
        const RectF inner(field.X + 12, field.Y, field.Width - 24, field.Height);
        if (presetName.empty()) Text(L"Nome do preset", body, Palette::Faint, inner);
        else {
            Text(presetName, body, Palette::Text, inner);
            Fill({inner.X + std::min(TextWidth(presetName, body), inner.Width) + 1, field.Y + 8, 1, 18}, Palette::Text);
        }
        Mark(field, Hit::PresetName);
        const bool canSave = !presetName.empty();
        Round(save, 6, canSave ? (IsHot(Hit::PresetSave) ? Palette::AccentHover : Palette::Accent) : Palette::Plate,
            canSave ? Palette::None : Palette::Border);
        Text(L"Salvar", GetFont(Face::Semibold, 13), canSave ? Palette::OnAccent : Palette::Faint, save, StringAlignmentCenter);
        Mark(save, Hit::PresetSave);
        if (!presetStatus.empty()) Text(presetStatus, GetFont(Face::Sans, 12), Palette::Muted, {LeftX + 2, 210, LeftW, 18});

        // Lista
        Text(L"PRESETS · " + std::to_wstring(visible.size()), GetFont(Face::Semibold, 12), Palette::Faint, {LeftX + 2, 238, LeftW, 18});
        const RectF listPort(LeftX, 262, LeftW, H - 262 - 16);
        constexpr float RowStep = 62, RowH = 56;
        presetListMax = std::max(0.0f, visible.size() * RowStep - listPort.Height);
        presetListScroll = std::clamp(presetListScroll, 0.0f, presetListMax);
        {
            const auto outside = g->Save();
            g->SetClip(listPort, CombineModeIntersect);
            for (std::size_t n = 0; n < visible.size(); ++n) {
                const int index = visible[n];
                const RectF row(LeftX, listPort.Y + n * RowStep - presetListScroll, LeftW - 12, RowH);
                if (row.GetBottom() < listPort.Y || row.Y > listPort.GetBottom()) continue;
                RectF hit = row;
                if (hit.Intersect(listPort)) Mark(hit, Hit::PresetSelect, index);
                const bool selected = index == presetSelected;
                Round(row, 6, selected ? Palette::Raised : IsHot(Hit::PresetSelect, index) ? Palette::Hover : Palette::Plate,
                    selected ? Palette::Accent : Palette::Border);
                Text(all[static_cast<std::size_t>(index)].preset.name, GetFont(Face::Display, 14), Palette::Text,
                    {row.X + 14, row.Y + 8, row.Width - 28, 20});
                const auto counts = MenuModel::PresetCounts(all[static_cast<std::size_t>(index)].preset);
                auto& mono = GetFont(Face::Mono, 12.5f);
                Text(L"CT " + std::to_wstring(counts.first), mono, counts.first ? TeamColor[0] : Palette::Faint, {row.X + 14, row.Y + 31, 80, 18});
                Text(L"T " + std::to_wstring(counts.second), mono, counts.second ? TeamColor[1] : Palette::Faint, {row.X + 94, row.Y + 31, 80, 18});
            }
            g->Restore(outside);
        }
        if (presetListMax > 0) {
            const float height = std::max(30.0f, listPort.Height * listPort.Height / (visible.size() * RowStep));
            const float y = listPort.Y + (listPort.Height - height) * presetListScroll / presetListMax;
            Round({LeftX + LeftW - 5, y, 4, height}, 2, Palette::Scroll);
        }
        if (visible.empty()) {
            Text(all.empty() ? L"Nenhum preset ainda. Escolha suas skins e salve aqui." : L"Nenhum preset com skins desta equipe.",
                GetFont(Face::Sans, 13), Palette::Muted, {LeftX, listPort.Y + 18, LeftW - 12, 20}, StringAlignmentCenter);
            return;
        }

        // Skins do preset escolhido
        const auto& stored = all[static_cast<std::size_t>(presetSelected)];
        Text(stored.preset.name, GetFont(Face::Condensed, 19), Palette::Text, {RightX, 100, RightW - 300, 26});
        const auto counts = MenuModel::PresetCounts(stored.preset);
        Text(L"CT " + std::to_wstring(counts.first) + L" skins   ·   T " + std::to_wstring(counts.second) + L" skins",
            GetFont(Face::Mono, 12.5f), Palette::Faint, {RightX, 128, RightW - 300, 18});
        const RectF remove(W - 24 - 140, 98, 140, 32), load(remove.X - 10 - 130, 98, 130, 32);
        const bool confirming = presetConfirmDelete == presetSelected;
        Round(load, 6, IsHot(Hit::PresetLoad) ? Palette::AccentHover : Palette::Accent);
        Text(L"Carregar", GetFont(Face::Semibold, 13), Palette::OnAccent, load, StringAlignmentCenter);
        Mark(load, Hit::PresetLoad);
        Round(remove, 6, confirming ? Mix(Palette::Inset, 0xeb4b4b, 0.30f) : IsHot(Hit::PresetDelete) ? Palette::Key : Palette::Plate,
            confirming ? 0xeb4b4b : Palette::BorderStrong);
        Text(confirming ? L"Confirmar exclusão" : L"Excluir", GetFont(Face::Sans, 12.5f),
            confirming ? 0xff8f8f : Palette::Text, remove, StringAlignmentCenter);
        Mark(remove, Hit::PresetDelete);

        const auto entries = MenuModel::PresetEntries(stored.preset, presetFilter);
        const RectF port(RightX, 150, RightW, H - 150 - 16);
        constexpr float EntryStep = 38, EntryH = 34, HeaderH = 30;
        float content = 0;
        {
            int lastTeam = -1;
            for (const auto& entry : entries) {
                if (static_cast<int>(entry.team) != lastTeam) { lastTeam = static_cast<int>(entry.team); content += HeaderH; }
                content += EntryStep;
            }
        }
        presetDetailMax = std::max(0.0f, content - port.Height);
        presetDetailScroll = std::clamp(presetDetailScroll, 0.0f, presetDetailMax);
        if (entries.empty())
            Text(presetFilter == 0 ? L"Este preset não tem skins de CT." : presetFilter == 1 ? L"Este preset não tem skins de T." : L"Este preset está vazio.",
                GetFont(Face::Sans, 13), Palette::Muted, {RightX, port.Y + 18, RightW, 20}, StringAlignmentCenter);
        const auto outside = g->Save();
        g->SetClip(port, CombineModeIntersect);
        float y = port.Y - presetDetailScroll;
        int lastTeam = -1;
        for (const auto& entry : entries) {
            if (static_cast<int>(entry.team) != lastTeam) {
                lastTeam = static_cast<int>(entry.team);
                const unsigned tint = TeamColor[lastTeam];
                Dot(RightX + 2, y + 9, 8, tint);
                std::size_t count = 0;
                for (const auto& other : entries) count += other.team == entry.team;
                Text(std::wstring(lastTeam == 0 ? L"CT" : L"T") + L" · " + std::to_wstring(count),
                    GetFont(Face::Semibold, 12.5f), Mix(tint, 0xffffff, 0.45f), {RightX + 16, y + 3, 200, 20});
                y += HeaderH;
            }
            const RectF row(RightX, y, RightW - 12, EntryH);
            y += EntryStep;
            if (row.GetBottom() < port.Y || row.Y > port.GetBottom()) continue;
            Round(row, 6, Palette::Plate, Palette::Border);
            Dot(row.X + 12, row.Y + EntryH / 2 - 4, 8, entry.rarity ? entry.rarity : Palette::DotIdle);
            Text(entry.weapon, GetFont(Face::Display, 13.5f), Palette::Text, {row.X + 30, row.Y, 150, EntryH});
            Text(entry.skin, GetFont(Face::Sans, 13), Palette::Text, {row.X + 188, row.Y, 250, EntryH});
            Text(entry.detail, GetFont(Face::Mono, 12), Palette::Muted, {row.X + 440, row.Y, row.Width - 452, EntryH}, StringAlignmentFar);
        }
        g->Restore(outside);
        if (presetDetailMax > 0) {
            const float height = std::max(30.0f, port.Height * port.Height / content);
            const float top = port.Y + (port.Height - height) * presetDetailScroll / presetDetailMax;
            Round({RightX + RightW - 5, top, 4, height}, 2, Palette::Scroll);
        }
    }

    void Paint(HDC dc, const RECT& client, RECT dirty) {
        const int width = std::max<int>(client.right - client.left, 1), height = std::max<int>(client.bottom - client.top, 1);
        if (buffer.Ensure(dc, width, height)) dirty = client;
        if (!buffer.dc || dirty.right <= dirty.left || dirty.bottom <= dirty.top) return;
        {
            Graphics canvas(buffer.dc);
            Configure(canvas, scale);
            clip = RectF((dirty.left - 1) / scale, (dirty.top - 1) / scale,
                (dirty.right - dirty.left + 2) / scale, (dirty.bottom - dirty.top + 2) / scale);
            canvas.SetClip(clip);
            g = &canvas;
            StartLoadBudget();
            images.BeginPaint(); previews.BeginPaint(); tiles.BeginPaint(); stickerImages.BeginPaint();
            Fill(clip, Palette::Window);
            DrawTitleBar();
            if (presetPanel) DrawPresetPanel();
            else { DrawRail(); DrawCatalog(); DrawInspector(); }
            g = nullptr;
        }
        BitBlt(dc, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top, buffer.dc, dirty.left, dirty.top, SRCCOPY);
    }

    // ---- invalidacao e hover ----------------------------------------------
    void Invalidate(HWND window, const RectF& logical) const {
        RECT area{static_cast<LONG>(std::floor(logical.X * scale)) - 2, static_cast<LONG>(std::floor(logical.Y * scale)) - 2,
            static_cast<LONG>(std::ceil(logical.GetRight() * scale)) + 2, static_cast<LONG>(std::ceil(logical.GetBottom() * scale)) + 2};
        InvalidateRect(window, &area, FALSE);
    }
    void Invalidate(HWND window, int section) const { Invalidate(window, Section::Bounds[section]); }
    void InvalidateGrid(HWND window) const { Invalidate(window, RectF(Layout::CatalogX, Layout::GridTop, Layout::CatalogW, Layout::H - Layout::GridTop)); }
    void ResetHover(HWND window) {
        if (pointer.hot != Hit::None) { Invalidate(window, pointer.bounds); pointer.hot = Hit::None; pointer.argument = -1; }
        pointer.rehover = true;
    }
    const HitRegion* Find(PointF point) const {
        for (const auto& section : regions)
            for (auto region = section.rbegin(); region != section.rend(); ++region)
                if (region->bounds.Contains(point)) return &*region;
        return nullptr;
    }
    void Rehover(HWND window) {
        pointer.rehover = false;
        POINT cursor{};
        if (drag != Hit::None || !GetCursorPos(&cursor) || WindowFromPoint(cursor) != window) return;
        ScreenToClient(window, &cursor);
        const PointF point{cursor.x / scale, cursor.y / scale};
        if (const auto* region = Find(point)) {
            pointer.hot = region->hit; pointer.argument = region->argument; pointer.bounds = region->bounds;
            Invalidate(window, pointer.bounds);
        }
    }
    // Hover generico: so o elemento que perdeu e o que ganhou o destaque sao redesenhados.
    void Hover(HWND window, const HitRegion* region) {
        if (!pointer.tracking) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
            pointer.tracking = TrackMouseEvent(&track) != FALSE;
        }
        const auto hit = region ? region->hit : Hit::None;
        const int argument = region ? region->argument : -1;
        if (hit == pointer.hot && argument == pointer.argument) return;
        if (pointer.hot != Hit::None) Invalidate(window, pointer.bounds);
        // O "x" de um adesivo aparece com o mouse sobre o slot: redesenha o slot inteiro.
        if (hit == Hit::StickerSlot || pointer.hot == Hit::StickerSlot || hit == Hit::StickerClear || pointer.hot == Hit::StickerClear)
            Invalidate(window, RectF(Layout::IX, Layout::StickerY, Layout::IW, Layout::StickerTile));
        // Idem para o "x" do chip do chaveiro.
        if (hit == Hit::KeychainOpen || pointer.hot == Hit::KeychainOpen || hit == Hit::KeychainClear || pointer.hot == Hit::KeychainClear)
            Invalidate(window, RectF(Layout::IX, Layout::RemoveY, Layout::IW, 30));
        pointer.hot = hit; pointer.argument = argument;
        if (region) { pointer.bounds = region->bounds; Invalidate(window, pointer.bounds); }
    }

    // ---- aplicar na hora ---------------------------------------------------
    // Toda mudanca de ajuste vai para o jogo e para o INI em seguida. Uma skin ainda nao
    // escolhida (faca/luva sem acabamento) espera a escolha na grade.
    void ApplyNow() {
        if (model.Stopped() || !model.Dirty()) return;
        if (model.Draft().enabled && !model.Skin()) return;
        const auto* result = model.Apply();
        if (model.Dirty()) status = result; // recusado: mostra o motivo
    }

    // ---- entrada --------------------------------------------------------
    PointF Logical(LPARAM lp) const { return {GET_X_LPARAM(lp) / scale, GET_Y_LPARAM(lp) / scale}; }
    void DragSlider(float x) {
        const auto* skin = model.Skin();
        if (!skin) return;
        const float position = std::clamp((x - Layout::IX - Layout::SliderKnob / 2) / (Layout::IW - Layout::SliderKnob), 0.0f, 1.0f);
        const float wear = skin->minWear + position * (skin->maxWear - skin->minWear);
        model.SetWear(std::round(wear * 1000) / 1000);
    }
    void SelectEquipment(std::size_t index) {
        model.SelectEquipment(index);
        scroll = 0; reveal = true; revealRail = true;
        EndSeedEdit(true);
        CloseStickerPicker();
        CloseKeychainPicker();
        skyPicker = false;
    }
    void CloseStickerPicker() {
        if (stickerSlot < 0) return;
        stickerSlot = -1; stickerValid = false;
        model.SetQuery(L""); scroll = 0; reveal = true;
    }
    void CloseKeychainPicker() {
        if (!keychainPicker) return;
        keychainPicker = false; keychainValid = false;
        model.SetQuery(L""); scroll = 0; reveal = true;
    }
    void OpenKeychainPicker() {
        if (keychainPicker) { CloseKeychainPicker(); return; } // clicar de novo volta para as skins
        CloseStickerPicker();
        model.SetQuery(L"");
        skyPicker = false;
        keychainPicker = true; keychainValid = false; scroll = 0;
    }
    // Anda de ponto em ponto da marcacao do modelo (o jogo prende o chaveiro na superficie
    // mais proxima: passos livres em x/y/z nao mudavam o lugar). Padrao volta a 0, 0, 0.
    void MoveKeychain(int move) {
        switch (move) {
        case MoveLeft: model.StepKeychain(cs2::KeychainStep::Back); break;
        case MoveRight: model.StepKeychain(cs2::KeychainStep::Forward); break;
        case MoveUp: model.StepKeychain(cs2::KeychainStep::Up); break;
        case MoveDown: model.StepKeychain(cs2::KeychainStep::Down); break;
        case MoveReset: model.SetKeychainOffset(0.0f, 0.0f, 0.0f); break;
        default: return;
        }
    }
    void OpenStickerPicker(int slot) {
        if (stickerSlot == slot) { CloseStickerPicker(); return; } // clicar de novo volta para as skins
        CloseKeychainPicker();
        if (stickerSlot < 0) model.SetQuery(L"");
        skyPicker = false;
        stickerSlot = slot; stickerValid = false; scroll = 0;
    }
    int EquipmentIndex(unsigned slot) const {
        for (int i = 0; i < static_cast<int>(std::size(EquipmentList)); ++i) if (EquipmentList[i].definition == slot) return i;
        return 0;
    }
    // Termina a edicao do campo numerico ativo (padrao ou StatTrak) e aplica.
    void EndSeedEdit(bool commit) {
        if (editing == Field::None) return;
        const auto field = editing;
        editing = Field::None;
        if (commit && !editText.empty()) {
            const int value = std::stoi(editText);
            if (field == Field::Seed) model.SetSeed(value);
            else model.SetStatTrak(value);
            ApplyNow();
        }
        editText.clear();
    }
    void BeginEdit(Field field) { EndSeedEdit(true); editing = field; editText.clear(); }
    void MoveSticker(int move) {
        if (stickerSlot < 0) return;
        const auto slot = static_cast<std::size_t>(stickerSlot);
        auto placement = model.Draft().placements[slot];
        const bool coarse = GetKeyState(VK_SHIFT) < 0;
        const float step = coarse ? 0.02f : 0.005f, turn = coarse ? 5.0f : 15.0f;
        switch (move) {
        case MoveLeft: placement.x -= step; break;   // x negativo: para a coronha
        case MoveRight: placement.x += step; break;  // x positivo: para o cano
        case MoveUp: placement.y -= step; break;     // y positivo: para baixo
        case MoveDown: placement.y += step; break;
        case RotateLeft: placement.rotation += turn; break;
        case RotateRight: placement.rotation -= turn; break;
        case MoveReset: placement = {}; break;
        default: return;
        }
        model.SetStickerPlacement(slot, placement);
    }
    void Click(HWND window, const HitRegion& region, PointF point) {
        if (region.hit != Hit::SeedField && region.hit != Hit::StatField) EndSeedEdit(true);
        if (region.hit != Hit::PresetDelete) presetConfirmDelete = -1;
        switch (region.hit) {
        case Hit::Close: PostMessageW(window, WM_CLOSE, 0, 0); break;
        case Hit::PresetOpen:
            if (presetPanel) presetPanel = false;
            else OpenPresetPanel();
            scroll = 0; reveal = true;
            break;
        case Hit::PresetBack: presetPanel = false; scroll = 0; reveal = true; break;
        case Hit::PresetFilter:
            presetFilter = region.argument - 1;
            presetListScroll = presetDetailScroll = 0; presetConfirmDelete = -1;
            break;
        case Hit::PresetName: break;
        case Hit::PresetSave: SavePresetNow(); break;
        case Hit::PresetSelect:
            presetSelected = region.argument; presetDetailScroll = 0; presetConfirmDelete = -1;
            break;
        case Hit::PresetLoad:
            if (presetSelected >= 0) {
                presetStatus = model.LoadPreset(static_cast<std::size_t>(presetSelected));
                visibleValid = false; scroll = 0; reveal = true; revealRail = true;
            }
            break;
        case Hit::PresetDelete:
            if (presetSelected < 0) break;
            if (presetConfirmDelete != presetSelected) { presetConfirmDelete = presetSelected; break; }
            presetStatus = model.DeletePreset(static_cast<std::size_t>(presetSelected));
            presetConfirmDelete = -1; presetSelected = -1; presetDetailScroll = 0;
            break;
        case Hit::SkyOpen:
            skyPicker = !skyPicker;
            if (skyPicker) { CloseStickerPicker(); CloseKeychainPicker(); }
            scroll = 0; reveal = true;
            break;
        case Hit::SkyBack: skyPicker = false; scroll = 0; reveal = true; break;
        case Hit::Sky:
            if (skySet) {
                const auto index = static_cast<std::size_t>(region.argument);
                skySet(index == 0 || index > cs2::SkyCount ? 0 : cs2::SkyCatalog[index - 1].id);
            }
            break;
        case Hit::RailItem: {
            if (region.argument < 0 || region.argument >= static_cast<int>(rail.size())) break;
            const auto item = rail[static_cast<std::size_t>(region.argument)];
            if (item.type == RailItem::Equipment) { SelectEquipment(static_cast<std::size_t>(item.index)); break; }
            if (item.type == RailItem::Header) {
                auto& closed = collapsed[static_cast<std::size_t>(item.category)];
                closed = !closed;
                break;
            }
            const auto slot = item.type == RailItem::Glove ? GloveSlot : KnifeSlot;
            if (model.Slot() != slot) SelectEquipment(static_cast<std::size_t>(EquipmentIndex(slot)));
            if (item.type == RailItem::Glove) model.SelectGlove(item.definition);
            else model.SelectKnife(item.definition);
            scroll = 0; reveal = true;
            ApplyNow();
            break;
        }
        case Hit::Skin:
            if (region.argument < static_cast<int>(visible.size())) { model.SelectSkin(visible[region.argument]->paint); ApplyNow(); }
            break;
        case Hit::Condition:
            if (const auto* skin = model.Skin()) {
                const auto& condition = Conditions[region.argument];
                model.SetWear(std::clamp(condition.low, skin->minWear, skin->maxWear));
                ApplyNow();
            }
            break;
        case Hit::Slider: drag = Hit::Slider; SetCapture(window); DragSlider(point.X); break; // aplica ao soltar
        case Hit::SeedMinus: model.SetSeed(model.Draft().seed - 1); ApplyNow(); break;
        case Hit::SeedPlus: model.SetSeed(model.Draft().seed + 1); ApplyNow(); break;
        case Hit::SeedRandom: model.SetSeed(static_cast<int>(random() % (MenuModel::MaxSeed + 1))); ApplyNow(); break;
        case Hit::SeedField: BeginEdit(Field::Seed); break;
        case Hit::StatField: BeginEdit(Field::StatTrak); break;
        case Hit::StatToggle: model.SetStatTrak(model.Draft().statTrak >= 0 ? -1 : 0); ApplyNow(); break;
        case Hit::Team:
            model.SetTeam(region.argument == 1 ? Team::T : Team::CT);
            CloseStickerPicker(); CloseKeychainPicker(); scroll = 0; reveal = true; revealRail = true; visibleValid = false;
            break;
        case Hit::StickerSlot: OpenStickerPicker(region.argument); break;
        case Hit::StickerClear: model.SetSticker(static_cast<std::size_t>(region.argument), 0); ApplyNow(); break;
        case Hit::StickerBack: CloseStickerPicker(); break;
        case Hit::StickerMove: MoveSticker(region.argument); ApplyNow(); break;
        case Hit::Sticker:
            if (stickerSlot >= 0) {
                // Primeiro cartao = "Nenhum"; os demais seguem a lista filtrada.
                const auto id = region.argument == 0 || region.argument > static_cast<int>(stickerVisible.size())
                    ? 0u : stickerVisible[region.argument - 1]->id;
                model.SetSticker(static_cast<std::size_t>(stickerSlot), id);
                ApplyNow();
            }
            break;
        case Hit::ScrollThumb: drag = Hit::ScrollThumb; dragOffset = point.Y - thumbY; SetCapture(window); break;
        case Hit::RailThumb: drag = Hit::RailThumb; dragOffset = point.Y - railThumbY; SetCapture(window); break;
        case Hit::Remove: model.SetEnabled(false); CloseStickerPicker(); CloseKeychainPicker(); ApplyNow(); break;
        case Hit::KeychainOpen: OpenKeychainPicker(); break;
        case Hit::KeychainClear: model.SetKeychain(0); ApplyNow(); break;
        case Hit::KeychainBack: CloseKeychainPicker(); break;
        case Hit::KeychainMove: MoveKeychain(region.argument); ApplyNow(); break;
        case Hit::Keychain: {
            // Primeiro cartao = "Nenhum"; os demais seguem a lista filtrada.
            const auto id = region.argument == 0 || region.argument > static_cast<int>(keychainVisible.size())
                ? 0u : keychainVisible[static_cast<std::size_t>(region.argument - 1)]->id;
            model.SetKeychain(id);
            ApplyNow();
            break;
        }
        default: break;
        }
    }
    // true = o caractere foi para o campo numerico.
    bool EditSeed(wchar_t character) {
        if (editing == Field::None) return false;
        const int maximum = editing == Field::Seed ? MenuModel::MaxSeed : MenuModel::MaxStatTrak;
        const std::size_t digits = editing == Field::Seed ? 4 : 6;
        if (character == 13) EndSeedEdit(true);
        else if (character == 27) EndSeedEdit(false);
        else if (character == 8) { if (!editText.empty()) editText.pop_back(); }
        else if (character >= L'0' && character <= L'9' && editText.size() < digits) {
            editText.push_back(character);
            if (std::stoi(editText) > maximum) editText = std::to_wstring(maximum);
        }
        return true;
    }
    void EditQuery(wchar_t character) {
        if (character < 32 && character != 8 && character != 27) return;
        auto query = model.Query();
        if (replaceQuery && (character == 8 || character == 27 || character >= 32)) query.clear();
        replaceQuery = false;
        if (character == 8) { if (!query.empty()) query.pop_back(); }
        else if (character == 27) query.clear();
        else if (character >= 32 && character != 127 && query.size() < 40) query.push_back(character);
        else return;
        model.SetQuery(std::move(query));
        scroll = 0;
    }
};

MenuView::MenuView(MenuModel& model, std::wstring thumbnails)
    : impl_(std::make_unique<Impl>(model, std::move(thumbnails))) {}
MenuView::~MenuView() = default;

SIZE MenuView::WindowSize() const noexcept {
    return {static_cast<LONG>(Width * impl_->scale + 0.5f), static_cast<LONG>(Height * impl_->scale + 0.5f)};
}
void MenuView::FitViewport(SIZE available) {
    const auto next = std::max(0.1f, std::min({1.0f, (available.cx - 16.0f) / Width, (available.cy - 16.0f) / Height}));
    if (std::fabs(next - impl_->scale) < 0.0001f) return;
    impl_->scale = next;
    impl_->images.Clear(); impl_->previews.Clear(); impl_->tiles.Clear(); impl_->buffer.Release();
}
void MenuView::ReleaseCaches() {
    auto& view = *impl_;
    if (view.g) return; // no meio de uma pintura: os bitmaps ainda estao em uso
    view.images.Clear(); view.previews.Clear(); view.tiles.Clear(); view.stickerImages.Clear();
    view.buffer.Release(); // a proxima pintura recria e desenha tudo
}
void MenuView::SetSkyHandlers(std::function<std::uint16_t()> get, std::function<void(std::uint16_t)> set) {
    impl_->skyGet = std::move(get); impl_->skySet = std::move(set);
}

void MenuView::SetStatus(HWND window, const std::wstring& status) {
    if (status == impl_->status) return;
    impl_->status = status;
    impl_->Invalidate(window, RectF(Layout::IX, Layout::PreviewY, Layout::IW, 40));
}
std::wstring MenuView::FindThumbnails(std::wstring start) {
    for (int level = 0; level < 6 && !start.empty(); ++level) {
        for (const auto* folder : {L"\\thumbs", L"\\data\\thumbs"}) {
            const auto candidate = start + folder;
            if (GetFileAttributesW((candidate + L"\\index.json").c_str()) != INVALID_FILE_ATTRIBUTES) return candidate;
        }
        const auto slash = start.find_last_of(L"\\/");
        if (slash == std::wstring::npos) break;
        start.resize(slash);
    }
    return {};
}

bool MenuView::Handle(HWND window, UINT message, WPARAM wp, LPARAM lp, LRESULT& result) {
    auto& view = *impl_;
    auto& model = view.model;
    view.mainWindow = window;
    const auto repaint = [&] { InvalidateRect(window, nullptr, FALSE); };
    result = 0;
    switch (message) {
    case WM_ERASEBKGND: result = 1; return true;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        RECT client{};
        GetClientRect(window, &client);
        if (const auto target = BeginPaint(window, &paint)) { view.Paint(target, client, paint.rcPaint); EndPaint(window, &paint); }
        if (view.loadsPending) view.InvalidateGrid(window); // continua carregando miniaturas
        if (view.pointer.rehover) view.Rehover(window);
        return true;
    }
    case WM_NCHITTEST: {
        // O espaco livre da barra de titulo arrasta a janela; os botoes continuam clicaveis.
        POINT point{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(window, &point);
        const PointF logical{point.x / view.scale, point.y / view.scale};
        if (logical.Y < Layout::TitleH && !view.Find(logical)) { result = HTCAPTION; return true; }
        return false;
    }
    case WM_MOUSEMOVE: {
        const auto point = view.Logical(lp);
        if (view.drag == Hit::Slider) { view.DragSlider(point.X); view.Invalidate(window, Section::Inspector); return true; }
        if (view.drag == Hit::ScrollThumb) {
            if (view.thumbTravel > 0)
                view.scroll = std::clamp((point.Y - view.dragOffset - Layout::GridTop - 2) / view.thumbTravel, 0.0f, 1.0f) * view.scrollMax;
            view.InvalidateGrid(window);
            return true;
        }
        if (view.drag == Hit::RailThumb) {
            if (view.railThumbTravel > 0)
                view.railScroll = std::clamp((point.Y - view.dragOffset - Layout::TitleH - 4) / view.railThumbTravel, 0.0f, 1.0f) * view.railMax;
            view.Invalidate(window, Section::Rail);
            return true;
        }
        view.Hover(window, view.Find(point));
        return true;
    }
    case WM_MOUSELEAVE:
        view.pointer.tracking = false;
        if (view.pointer.hot != Hit::None) {
            view.Invalidate(window, view.pointer.bounds);
            if (view.pointer.hot == Hit::StickerSlot || view.pointer.hot == Hit::StickerClear)
                view.Invalidate(window, RectF(Layout::IX, Layout::StickerY, Layout::IW, Layout::StickerTile));
            view.pointer.hot = Hit::None; view.pointer.argument = -1;
        }
        return true;
    case WM_LBUTTONDOWN: {
        SetFocus(window);
        BringWindowToTop(window);
        const auto point = view.Logical(lp);
        if (const auto* region = view.Find(point)) {
            const HitRegion copy = *region;
            view.Click(window, copy, point);
            if (view.drag == Hit::None) view.ResetHover(window);
        } else view.EndSeedEdit(true);
        repaint();
        return true;
    }
    case WM_LBUTTONUP:
        if (view.drag != Hit::None) {
            if (view.drag == Hit::Slider) view.ApplyNow();
            view.drag = Hit::None; ReleaseCapture(); view.ResetHover(window); repaint();
        }
        return true;
    case WM_CAPTURECHANGED:
        if (view.drag != Hit::None) {
            if (view.drag == Hit::Slider) view.ApplyNow();
            view.drag = Hit::None; repaint();
        }
        return true;
    case WM_MOUSEWHEEL: {
        // A roda rola a coluna sob o cursor (lp vem em coordenadas de tela).
        POINT cursor{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(window, &cursor);
        const PointF point{cursor.x / view.scale, cursor.y / view.scale};
        const float steps = GET_WHEEL_DELTA_WPARAM(wp) / 120.0f;
        view.ResetHover(window);
        if (view.presetPanel) {
            if (point.Y >= Layout::TitleH) {
                auto& offset = point.X < 436 ? view.presetListScroll : view.presetDetailScroll;
                const float limit = point.X < 436 ? view.presetListMax : view.presetDetailMax;
                offset = std::clamp(offset - steps * 62.0f, 0.0f, limit);
                repaint();
            }
        } else if (point.X < Layout::RailW && point.Y >= Layout::TitleH) {
            view.railScroll = std::clamp(view.railScroll - steps * Layout::RowH * 3, 0.0f, view.railMax);
            view.Invalidate(window, Section::Rail);
        } else if (point.X >= Layout::CatalogX && point.X < Layout::InspectorX && point.Y >= Layout::GridTop) {
            view.scroll = std::clamp(view.scroll - steps * (Layout::CardH + Layout::CardGap), 0.0f, view.scrollMax);
            view.InvalidateGrid(window);
        }
        return true;
    }
    case WM_KEYDOWN: {
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (wp == 'V') { SendMessageW(window, WM_PASTE, 0, 0); return true; }
            if (wp == 'A') { view.replaceQuery = true; return true; }
        }
        if (view.editing != Field::None && (wp == VK_UP || wp == VK_DOWN)) {
            const auto field = view.editing;
            view.EndSeedEdit(true);
            const int step = wp == VK_UP ? 1 : -1;
            if (field == Field::Seed) model.SetSeed(model.Draft().seed + step);
            else model.SetStatTrak(std::max(0, model.Draft().statTrak + step));
            view.ApplyNow();
            view.editing = field; // continua editando: as setas so ajustam
            view.Invalidate(window, Section::Inspector);
            return true;
        }
        const float page = Layout::H - Layout::GridTop - 40;
        float next = view.scroll;
        if (wp == VK_NEXT) next += page;
        else if (wp == VK_PRIOR) next -= page;
        else if (wp == VK_HOME) next = 0;
        else if (wp == VK_END) next = view.scrollMax;
        else return false;
        view.scroll = std::clamp(next, 0.0f, view.scrollMax);
        view.ResetHover(window);
        view.InvalidateGrid(window);
        return true;
    }
    case WM_PASTE: {
        if (!OpenClipboard(window)) return true;
        const bool intoPresetName = view.presetPanel;
        struct ClipboardGuard { ~ClipboardGuard() { CloseClipboard(); } } clipboardGuard;
        const auto data = GetClipboardData(CF_UNICODETEXT);
        if (const auto* text = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr) {
            struct TextGuard { HGLOBAL data; ~TextGuard() { GlobalUnlock(data); } } textGuard{data};
            const auto capacity = GlobalSize(data) / sizeof(wchar_t);
            if (intoPresetName) {
                for (std::size_t i = 0; i < capacity && text[i] && view.presetName.size() < MaxPresetName; ++i)
                    if (text[i] >= 32 && text[i] != 127) view.presetName.push_back(text[i]);
                InvalidateRect(window, nullptr, FALSE);
                return true;
            }
            auto query = view.replaceQuery ? std::wstring{} : model.Query();
            for (std::size_t i = 0; i < capacity && text[i] && query.size() < 40; ++i)
                if (text[i] >= 32 && text[i] != 127) query.push_back(text[i]);
            model.SetQuery(std::move(query)); view.replaceQuery = false; view.scroll = 0;
            view.ResetHover(window);
            view.Invalidate(window, Section::Catalog);
        }
        return true;
    }
    case WM_CHAR:
        if (view.EditSeed(static_cast<wchar_t>(wp))) { view.Invalidate(window, Section::Inspector); view.Invalidate(window, Section::Rail); return true; }
        if (view.presetPanel) { view.EditPresetName(static_cast<wchar_t>(wp)); repaint(); return true; }
        if (view.skyPicker) return true; // o seletor de ceu nao tem busca
        view.EditQuery(static_cast<wchar_t>(wp));
        view.ResetHover(window);
        view.Invalidate(window, Section::Catalog);
        return true;
    case MenuMessage::SelectEquipment:
        if (wp >= std::size(EquipmentList)) return true;
        view.SelectEquipment(static_cast<std::size_t>(wp)); repaint(); result = 1; return true;
    case MenuMessage::SelectKnife:
        result = model.SelectKnife(static_cast<unsigned>(wp)); view.scroll = 0; view.reveal = true; repaint(); return true;
    case MenuMessage::SelectGlove:
        result = model.SelectGlove(static_cast<unsigned>(wp)); view.scroll = 0; view.reveal = true; repaint(); return true;
    case MenuMessage::SelectSkin: result = model.SelectSkin(static_cast<int>(wp)); repaint(); return true;
    case MenuMessage::QueryPaint: result = model.Draft().paintKit; return true;
    case MenuMessage::QueryLegacy: result = model.Draft().legacyModel; return true;
    case MenuMessage::QueryEquipmentCount: result = static_cast<LRESULT>(std::size(EquipmentList)); return true;
    case MenuMessage::Apply: view.status = model.Apply(); repaint(); result = 1; return true;
    case MenuMessage::SetSeed: model.SetSeed(static_cast<int>(wp)); repaint(); result = model.Draft().seed; return true;
    case MenuMessage::QuerySeed: result = model.Draft().seed; return true;
    case MenuMessage::OpenCategory: {
        if (wp >= static_cast<WPARAM>(CategoryCount)) return true;
        result = view.RevealCategory(static_cast<int>(wp));
        view.Invalidate(window, Section::Rail);
        UpdateWindow(window); // marca as linhas visiveis para o clique que vem a seguir
        return true;
    }
    default: return false;
    }
}

} // namespace ui
