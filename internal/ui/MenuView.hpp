#pragma once
// Janela do menu desenhada com GDI+ (sem controles filhos). Nao cria a janela:
// o dono registra a classe, cria um WS_POPUP com WindowSize() e encaminha as
// mensagens para Handle(). Tudo aqui roda na thread de UI do dono.
#include <windows.h>
#include <functional>
#include <memory>
#include <string>
#include "MenuModel.hpp"
#include "../cs2/WallOptions.hpp"

namespace ui {

// Mensagens de automacao (testes e ferramentas): SendMessage para a janela.
namespace MenuMessage {
constexpr UINT SelectEquipment = WM_APP + 16;     // wParam = indice em EquipmentList; devolve 1 se aceito
constexpr UINT SelectKnife = WM_APP + 17;         // wParam = definicao do modelo; devolve 1 se aceito
constexpr UINT SelectSkin = WM_APP + 18;          // wParam = Paint Kit; devolve 1 se aceito
constexpr UINT QueryPaint = WM_APP + 19;          // devolve o Paint Kit do rascunho
constexpr UINT QueryLegacy = WM_APP + 20;         // devolve 1 se o rascunho usa o modelo antigo
constexpr UINT QueryEquipmentCount = WM_APP + 21; // devolve o numero de equipamentos
constexpr UINT Apply = WM_APP + 22;               // aplica o rascunho
constexpr UINT SelectGlove = WM_APP + 23;         // wParam = glove model definition
constexpr UINT SetSeed = WM_APP + 24;             // wParam = padrao (0..1000); devolve o valor aceito
constexpr UINT QuerySeed = WM_APP + 25;           // devolve o padrao do rascunho
// wParam = categoria (0 Pistolas ... 6 Agentes): rola a lista de armas ate o grupo e
// devolve MAKELONG(x, y) do centro do primeiro item, em coordenadas logicas; 0 se vazio.
constexpr UINT OpenCategory = WM_APP + 26;
}

class MenuView {
public:
    static constexpr int Width = 1200, Height = 696; // tamanho logico (96 DPI)

    // thumbnails: pasta com <arma>_<paint>.png; vazia = sem imagens.
    MenuView(MenuModel& model, std::wstring thumbnails, bool standalone = false);
    ~MenuView();
    MenuView(const MenuView&) = delete;
    MenuView& operator=(const MenuView&) = delete;

    // Tamanho do cliente em pixels: Width x Height vezes a escala do monitor,
    // reduzida se a area de trabalho for menor que a janela.
    SIZE WindowSize() const noexcept;
    // Fit the same UI into a game client area; no desktop-sized popup needed.
    void FitViewport(SIZE available);
    // Libera miniaturas, cartoes e o back buffer (dezenas de MB em DPI alto).
    // Chamar ao esconder o menu; a proxima abertura recarrega aos poucos.
    void ReleaseCaches();
    // true = mensagem tratada; `result` e o valor a devolver do WndProc.
    bool Handle(HWND window, UINT message, WPARAM wp, LPARAM lp, LRESULT& result);

    // Botao "Ceu": id atual (SkyCatalog, 0 = original do mapa) e escolha de um novo.
    void SetSkyHandlers(std::function<std::uint16_t()> get, std::function<void(std::uint16_t)> set);
    // Botao "Walls": abre o painel de glow e ESP. `get` devolve as opcoes atuais; `step` avanca
    // uma opcao ao proximo valor (aplica e salva na hora).
    void SetWallHandlers(std::function<cs2::WallSettings()> get, std::function<void(cs2::WallOpt)> step);
    // Offline visual QA; renders the same code path without opening a game window.
    bool SavePreview(const std::wstring& path);
    void SetStatus(HWND window, const std::wstring& status);

    // Procura <dir>/thumbs ou <dir>/data/thumbs subindo a partir de `start`.
    static std::wstring FindThumbnails(std::wstring start);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ui
