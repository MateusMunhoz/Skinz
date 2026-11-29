# Pesquisa da referência Osiris

Origem solicitada: https://github.com/danielkrupinski/Osiris/tree/master/Source
Cópia em `research/Osiris`; commit estudado:
`90d0c333a071d704e8adc0868448f2de073681fc` (04/11/2026).

## O que foi encontrado

O master consultado não fornece uma implementação de troca de pinturas das armas
empunhadas ou inventário cosmético. A presença de PaintKitIndex não significa um
skinchanger: `GameClient/Econ/FauxItemId.h` codifica um ID para prévias 3D, usado em
`Features/Visuals/ModelGlow/Preview/WeaponModelGlowPreview.h` e
`UI/Panorama/Tabs/VisualsTab/ViewmodelModPreviewPanel.h`.
Não aplicamos FauxItemId a uma arma como substituto dos seus atributos reais.

Referências primárias lidas:

- Source/dllmain.cpp: entrada e inicialização do contexto.
- Source/GlobalContext/GlobalContext.h: contexto parcial e conclusão adiada na thread do jogo.
- Source/Hooks/PeepEventsHook.h: integração com SDL por ponto específico.
- Source/GameMemoryValidation/GameMemoryValidator.h: resultado de validação persistido.
- Source/GameClient/Econ/FauxItemId.h: composição tipada do ID de prévia.
- Source/CS2/Econ/PaintKitIndex.h: enum de IDs usados nessas prévias.

Links são relativos a https://github.com/danielkrupinski/Osiris/tree/90d0c333a071d704e8adc0868448f2de073681fc/.

## Decisões da nova base

Inspirada na separação de contexto/ciclo de vida do Osiris: inicialização adiada,
binding separado por build, estado consultável e recusa diante de ABI divergente.
A implementação é própria e não é um fork completo nem copia funções de combate,
glow ou som. DllMain não agenda inicialização nem cria threads. O carregador usa
um hook de mensagens Win32 temporário na thread da janela para instalar a
integração fora do loader lock; o menu compartilha seu loop de mensagens.
As escritas continuam na
fase de atualização do motor, com limites de frequência e perfis independentes.

A interface desta primeira revisão é Win32 dentro da DLL. O Osiris usa Panorama;
esta implementação ainda não utiliza Panorama nem suas assinaturas de interface.
Optou-se por remover o caminho DX11 da versão anterior e permitir testar o núcleo
sem o custo de um overlay em cada frame. Isso não comprova que o problema de FPS
ou a aparência foi resolvido: tais resultados exigem teste real no jogo.
