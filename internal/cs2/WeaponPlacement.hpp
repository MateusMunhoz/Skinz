#pragma once
// Regras de posicao de adesivos e chaveiros por arma, tiradas da marcacao do proprio
// modelo (WeaponMarkup.hpp, gerado por tools/gen_weapon_markup.py). Sem Win32: usado pelo
// menu, pela integracao e pelos testes.
//
// Por que a posicao livre so funcionava na AK-47: o codigo do jogo e o mesmo para toda
// arma, mas o menu so liberava a AK (a unica calibrada) e os limites eram fixos. Alem
// disso cada modelo marca um numero proprio de slots (4 na AK, ate 8 no MP5-SD antigo):
// o construtor de adesivos (client.dll 0x7880C0) pega a posicao padrao do slot N no
// StickerMarkup com Index = "sticker slot N schema" (ou N, sem o atributo); sem marcacao
// com esse Index (0x78C740 devolve 0) o adesivo nao tem onde ficar. Por isso o 5o slot da
// AK nunca aparecia.
#include "WeaponMarkup.hpp"
#include "../instrumentation/ItemPropertyManager.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include <string>

namespace cs2 {

inline bool StickerSlotMarked(const MarkupVariant* markup, std::size_t slot) noexcept {
    return markup && slot < MarkupSlots && ((markup->stickerMask >> slot) & 1u);
}
// Index de StickerMarkup que ancora o slot (valor de "sticker slot N schema"): o proprio
// slot quando o modelo o marca; senao o primeiro Index marcado, e o adesivo e levado ao
// lugar escolhido pelo deslocamento. Sem dados do modelo: o proprio slot (como antes).
inline int StickerAnchor(const MarkupVariant* markup, std::size_t slot) noexcept {
    if (!markup || !markup->stickerMask || StickerSlotMarked(markup, slot)) return static_cast<int>(slot);
    for (std::size_t index = 0; index < MarkupSlots; ++index)
        if (StickerSlotMarked(markup, index)) return static_cast<int>(index);
    return static_cast<int>(slot);
}

struct OffsetRange { float minX, maxX, minY, maxY; };
// Deslocamentos que mantem o centro do adesivo dentro da area marcada do modelo (caixa
// dos Polygons), a partir da posicao da ancora. Sempre contem 0 (posicao padrao).
inline OffsetRange StickerOffsetRange(const MarkupVariant* markup, std::size_t slot) noexcept {
    constexpr float limit = instrumentation::StickerPlacement::MaxOffset;
    if (!markup || !markup->stickerMask) return {-limit, limit, -limit, limit};
    const auto anchor = static_cast<std::size_t>(StickerAnchor(markup, slot));
    const float ax = markup->stickerOffset[anchor][0], ay = markup->stickerOffset[anchor][1];
    const auto bound = [&](float value, bool low) {
        value = std::clamp(value, -limit, limit);
        return low ? std::min(value, 0.0f) : std::max(value, 0.0f);
    };
    return {bound(markup->stickerArea[0] - ax, true), bound(markup->stickerArea[2] - ax, false),
            bound(markup->stickerArea[1] - ay, true), bound(markup->stickerArea[3] - ay, false)};
}
inline instrumentation::StickerPlacement ClampStickerPlacement(const MarkupVariant* markup, std::size_t slot,
                                                              instrumentation::StickerPlacement placement) noexcept {
    const auto range = StickerOffsetRange(markup, slot);
    placement.x = std::clamp(placement.x, range.minX, range.maxX);
    placement.y = std::clamp(placement.y, range.minY, range.maxY);
    return placement;
}
// Posicao inicial de um adesivo num slot sem marcacao: o centro da area marcada, para nao
// nascer em cima do adesivo da ancora. Slots marcados comecam na posicao padrao.
inline instrumentation::StickerPlacement StickerStartPlacement(const MarkupVariant* markup, std::size_t slot) noexcept {
    if (!markup || !markup->stickerMask || StickerSlotMarked(markup, slot)) return {};
    const auto anchor = static_cast<std::size_t>(StickerAnchor(markup, slot));
    const auto snap = [](float value) { return std::round(value * 1000.0f) / 1000.0f; };
    instrumentation::StickerPlacement placement;
    placement.x = snap((markup->stickerArea[0] + markup->stickerArea[2]) / 2 - markup->stickerOffset[anchor][0]);
    placement.y = snap((markup->stickerArea[1] + markup->stickerArea[3]) / 2 - markup->stickerOffset[anchor][1]);
    if (placement.x == 0.0f) placement.x = 0.0f;
    if (placement.y == 0.0f) placement.y = 0.0f;
    return ClampStickerPlacement(markup, slot, placement);
}

struct OffsetBox { float min[3], max[3]; };
// Chaveiro: o jogo projeta o ponto na superficie de KeychainMarkup mais proxima, entao
// pontos fora dela so "grudam" na borda. A faixa e a caixa das superficies com 1 unidade
// de folga, e sempre inclui a origem (0, 0, 0 = posicao padrao do jogo).
inline bool SupportsKeychain(const MarkupVariant* markup) noexcept { return markup && markup->keychainQuads; }
inline OffsetBox KeychainOffsetRange(const MarkupVariant* markup) noexcept {
    constexpr float limit = instrumentation::KeychainSettings::MaxOffset, margin = 1.0f;
    OffsetBox box{};
    for (int axis = 0; axis < 3; ++axis) {
        if (!SupportsKeychain(markup)) { box.min[axis] = -limit; box.max[axis] = limit; continue; }
        box.min[axis] = std::clamp(std::min(markup->keychainBox[axis] - margin, 0.0f), -limit, 0.0f);
        box.max[axis] = std::clamp(std::max(markup->keychainBox[3 + axis] + margin, 0.0f), 0.0f, limit);
    }
    return box;
}
inline instrumentation::KeychainSettings ClampKeychain(const MarkupVariant* markup,
                                                       instrumentation::KeychainSettings keychain) noexcept {
    const auto box = KeychainOffsetRange(markup);
    float* axes[3] = {&keychain.x, &keychain.y, &keychain.z};
    for (int axis = 0; axis < 3; ++axis) {
        if (!std::isfinite(*axes[axis])) *axes[axis] = 0.0f;
        *axes[axis] = std::clamp(*axes[axis], box.min[axis], box.max[axis]);
        if (*axes[axis] == 0.0f) *axes[axis] = 0.0f; // sem -0
    }
    keychain.seed = std::clamp(keychain.seed, 0, instrumentation::KeychainSettings::MaxSeed);
    return keychain;
}

// Pontos de chaveiro do modelo (centros das superficies de KeychainMarkup, em ordem de x).
// O jogo prende o ponto do atributo na superficie mais proxima, entao passos livres em x/y/z
// quase nunca mudavam de superficie (visto no jogo: o chaveiro nao saia do lugar). O menu
// anda de ponto em ponto. Indice local da variante; -1 = sem pontos.
inline const float* KeychainPoint(const MarkupVariant* markup, int index) noexcept {
    if (!markup || index < 0 || index >= markup->keychainCount) return nullptr;
    return KeychainPoints[markup->keychainFirst + index];
}
inline int NearestKeychainPoint(const MarkupVariant* markup, const instrumentation::KeychainSettings& keychain) noexcept {
    int best = -1;
    float bestDistance = 0;
    for (int index = 0; markup && index < markup->keychainCount; ++index) {
        const auto* point = KeychainPoint(markup, index);
        const float dx = point[0] - keychain.x, dy = point[1] - keychain.y, dz = point[2] - keychain.z;
        const float distance = dx * dx + dy * dy + dz * dz;
        if (best < 0 || distance < bestDistance) { best = index; bestDistance = distance; }
    }
    return best;
}
enum class KeychainStep { Back, Forward, Up, Down };
// Proximo ponto a partir do atual (0, 0, 0 = posicao padrao: parte do ponto mais perto da
// origem, que e onde o jogo poe o chaveiro). Back/Forward: vizinho em x. Up/Down: o ponto
// mais acima/abaixo que fica mais perto em x. false = nao ha ponto nessa direcao.
inline bool StepKeychain(const MarkupVariant* markup, instrumentation::KeychainSettings& keychain, KeychainStep step) noexcept {
    const int current = NearestKeychainPoint(markup, keychain);
    if (current < 0) return false;
    const auto* here = KeychainPoint(markup, current);
    int next = -1;
    if (step == KeychainStep::Back || step == KeychainStep::Forward) {
        next = current + (step == KeychainStep::Forward ? 1 : -1);
    } else {
        float best = 0;
        for (int index = 0; index < markup->keychainCount; ++index) {
            const auto* point = KeychainPoint(markup, index);
            const float dz = point[2] - here[2];
            if (step == KeychainStep::Up ? dz <= 0.1f : dz >= -0.1f) continue;
            const float score = std::fabs(point[0] - here[0]) + 0.5f * std::fabs(dz);
            if (next < 0 || score < best) { next = index; best = score; }
        }
    }
    const auto* point = KeychainPoint(markup, next);
    if (!point) return false;
    keychain.x = point[0]; keychain.y = point[1]; keychain.z = point[2];
    return true;
}

// INI: Keychain=id:seed:x:y:z (ausente ou id 0 = sem chaveiro). Ler aceita so id ou id:seed.
inline std::wstring FormatKeychain(const instrumentation::KeychainSettings& keychain) {
    if (!keychain.id) return {};
    wchar_t text[96]{};
    swprintf(text, std::size(text), L"%u:%d:%.2f:%.2f:%.2f", keychain.id, keychain.seed, keychain.x, keychain.y, keychain.z);
    return text;
}
inline instrumentation::KeychainSettings ParseKeychain(const wchar_t* text) noexcept {
    instrumentation::KeychainSettings keychain;
    if (!text || !*text) return keychain;
    wchar_t* next = nullptr;
    const auto id = std::wcstoul(text, &next, 10);
    if (next == text || id > 0xFFFFFFu) return {};
    keychain.id = static_cast<std::uint32_t>(id);
    if (*next == L':') keychain.seed = static_cast<std::int32_t>(std::wcstol(next + 1, &next, 10));
    float* axes[3] = {&keychain.x, &keychain.y, &keychain.z};
    for (auto* axis : axes) if (*next == L':') *axis = std::wcstof(next + 1, &next);
    if (*next) return {}; // lixo no fim: ignora a linha inteira
    return keychain;
}

} // namespace cs2
