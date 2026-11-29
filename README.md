# CS2 SkinChanger — Windows x64

DLL interna Windows x64 para pinturas de armas e modelos de facas. A build
padrao aceita mapas locais; `build-remote` habilita sessoes remotas experimentalmente.
O projeto anterior foi preservado em `archive/v1/`. O código ativo está em
`internal/`; esta compilação não usa ImGui, DX11, Present ou hooks de renderização.
O menu é uma janela Win32 filha da janela do CS2, exibida sobre o jogo em modo
janela e ajustada ao seu tamanho. Perfis começam desativados; cada mudança no menu vale na hora e é salva no INI.

## Inventário local

Abra `Inventario.cmd` com Python 3.8+ e Tkinter instalados. Pesquise uma skin,
luva ou agente, selecione o item e use **Add copy**. Cada cópia guarda seu
desgaste e seed. Selecione uma cópia na coleção, escolha CT ou T e clique em
**Equip**. A coleção fica em `%LOCALAPPDATA%\SKinchang\inventory.sqlite3`.
**Export loadout** grava um perfil completo no formato `OfflineSkins.ini`.
Escolha um arquivo novo para preservar um perfil anterior. Para usar o perfil
no menu, coloque-o ao lado da DLL antes de iniciar. Os itens pertencem apenas
à coleção local do editor.

## Compilar

Binding atual: CS2 **1.42.0.1 / revisao 14201**, reconferido estaticamente em
2026-11-23. Release local e remota compiladas, dez grupos CTest aprovados em cada build
e checagem dos arquivos instalados aprovada. A DLL carregou no jogo e o menu
alternou por Insert. Depois de remover --insecure das opcoes Steam, a busca
Deathmatch iniciou com a DLL ativa, sem a mensagem de assinaturas; foi cancelada
antes de entrar no servidor. Renderizacao de skins em partida remota e
compatibilidade VAC futura permanecem sem validacao.

```powershell
cmake -S . -B build-local -A x64
cmake --build build-local --config Release -- /m:1 /nr:false
ctest --test-dir build-local -C Release --output-on-failure
```

Dependências: Visual Studio C++/SDK e CMake. A build ativa nao usa MinHook.
Não é necessário baixar ou vincular binários dos repositórios de pesquisa.

## Testar em mapa local

Com Steam aberto e CS2 encerrado, execute `./IniciarOffline.ps1`. O script abre
`de_dust2` com `-insecure` e inicializa a DLL pelo carregador. Se o jogo estiver em
outro caminho, informe `-CS2Path`. Não é preciso modificar a política de execução
para usar o carregador: também é possível iniciar manualmente o jogo com
`-insecure +map de_dust2` e executar `build-local/bin/Release/OfflineLauncher.exe`.

Para o teste singleplayer sem exigir esse argumento, use:

```powershell
.\IniciarOffline.ps1 -SemInsecure
```

O script continua abrindo apenas `de_dust2` local. A DLL verifica a conexão
loopback antes de cada atualização cosmética; o menu informa quando está
aguardando uma sessão local. O carregamento da DLL depende das restrições do
próprio jogo: retirar o argumento não comprova execução em Trusted Mode ou
compatibilidade com VAC. Nenhum bloqueio do jogo é contornado por este código.

A DLL é `build-local/bin/Release/OfflineSkinChanger.dll`. O carregador instala
temporariamente um hook Win32 de mensagens (`WH_CALLWNDPROC`) na thread que já
é dona da janela do CS2. A inicialização, consulta de estado e parada executam
nessa thread; o hook temporário é removido ao terminar o comando. O transporte
usa mensagens e memória compartilhada, sem `CreateRemoteThread` ou código de
bootstrap em uma thread nova. Apenas carregar a DLL não inicia a integração.
O menu também usa a thread da janela e o loop de mensagens já existente; o GDI+
é inicializado com a thread de fundo desativada e notificações nesse mesmo loop.
As atualizações cosméticas continuam no callback de fase do motor. O carregamento
depende das permissões normais do Windows e das restrições do processo.
O menu aparece inicialmente e **Insert** alterna sua visibilidade. Escolha a arma na
lista da esquerda e clique numa skin: ela entra no jogo na hora, sem botão de confirmar.
A Desert Eagle Kumicho Dragon usa 527; o modelo é escolhido automaticamente pelo catálogo.
`OfflineSkins.ini` é salvo ao lado da DLL. Desgaste usa ponto decimal de 0 a 1.

`OfflineLauncher.exe --status` consulta estado/contadores/tempo da atualização.
O campo `controlThread` identifica a thread que executou o comando.
`OfflineLauncher.exe --stop` interrompe as atualizações.
Para reativar ou carregar outra DLL compilada, reinicie o jogo: o módulo fica
fixado no processo até seu encerramento.

## Escopo e limites

Existe também uma compilação experimental que aceita sessões remotas:

```powershell
cmake -S . -B build-remote -A x64 -DCS2_ALLOW_REMOTE_COSMETICS=ON
cmake --build build-remote --config Release -- /m:1 /nr:false
ctest --test-dir build-remote -C Release --output-on-failure
```

Com essa compilação, execute `CarregarMod.cmd`. Ele inicia o CS2 pela Steam (-applaunch 730), com a opção
documentada `-allow_third_party_software`, sem `-insecure`, e tenta o carregamento
normal. Se o jogo já estiver aberto com argumentos incompatíveis, informa a
necessidade de reiniciá-lo. Essa opção ainda precisa ser validada com esta DLL;
não comprova compatibilidade com VAC ou servidores oficiais. **Insert** abre o menu. Ela usa
seu próprio INI ao lado da DLL; as configurações existentes foram copiadas na
primeira preparação desta build. `--status` mostra `remoteSessionsAllowed=1`.
O modo permite atualizações cosméticas em conexões remotas verificadas, mantendo
sign-on completo, validação de objetos, fase de atualização e limites de custo.
Não garante compatibilidade com servidores oficiais ou VAC e não contorna
bloqueios de carregamento do jogo. A opção CMake é OFF na compilação padrão.

### Duas compilações: só skin changer e com walls

`CarregarMod.cmd` carrega `build-remote`, que contém **somente o skin changer** (`CS2_WALLS=OFF`: o código de
glow, chams e ESP nem é compilado na DLL). `wallCarregarMod.cmd` carrega `build-wall`, a mesma DLL com as
walls (`CS2_WALLS=ON`), e abre o painel **Walls** no menu. Os dois usam o mesmo script
(`IniciarRemoto.ps1 -Build <pasta>`) e o mesmo INI por pasta. As walls só funcionam em sessão local
(loopback), mesmo na compilação remota; fora dela ficam desligadas e tudo é devolvido ao estado original.

```powershell
cmake -S . -B build-remote -A x64 -DCS2_ALLOW_REMOTE_COSMETICS=ON -DCS2_WALLS=OFF
cmake -S . -B build-wall -A x64 -DCS2_ALLOW_REMOTE_COSMETICS=ON -DCS2_WALLS=ON
cmake --build build-remote --config Release -- /m:1 /nr:false
cmake --build build-wall --config Release -- /m:1 /nr:false
```

`build-local` (`IniciarOffline.ps1`, mapa local) é compilada com `-DCS2_WALLS=ON`.

O carregador verifica a identidade PE, nove fingerprints e a tabela da interface
nos arquivos do jogo antes de carregar a DLL. Os scripts tambem fazem essa
verificacao antes de iniciar o jogo. Consulte os mesmos arquivos sem abrir o CS2:

```powershell
.\build-remote\bin\Release\OfflineLauncher.exe --check 'C:\Steam\steamapps\common\Counter-Strike Global Offensive\game\bin\win64\cs2.exe'
```

Uma checagem aprovada comprova somente correspondencia dos bindings estaticos;
nao atesta carregamento em runtime, renderizacao, operacao online ou compatibilidade VAC.

A inicialização exige cs2.exe e os binários específicos 1.42.0.1, revisao 14201.
Atualizações do jogo podem invalidar o binding. O projeto destina-se somente a
mapas locais na configuracao padrao. Antes de cada atualização cosmética, o binding exige o cliente de
rede verificado e sign-on completo; a build padrao tambem exige engine loopback.
Na build padrao, conexoes remotas bloqueiam novas escritas; estados desconhecidos
e desconexoes bloqueiam ambas as builds. Isso não descarrega a DLL
nem constitui proteção contra VAC. O script inicia um mapa local, sem conectar
a outros servidores. As skins não são adicionadas ao inventário Steam.

Escopo atual: pintura, desgaste, modelo antigo/novo das 35 armas com acabamento no jogo e troca de
modelo/pintura de facas. Não inclui luvas, agentes, adesivos ou inventário. Padrão começa em zero e
StatTrak em -1. O binding cosmético e seus testes foram reaproveitados da versão
anterior; o bootstrap, ciclo de vida e interface foram refeitos. M9 Gamma Doppler
570 e Fade 38 foram verificadas visualmente no mapa local após a correção de
materiais em 2026-11-15. A medição de FPS/GPU continua pendente.

Veja [pesquisa do Osiris](docs/OSIRIS.md), [validação](docs/VALIDACAO.md) e
[atribuições](THIRD_PARTY_NOTICES.md).

O seletor de skins utiliza um catálogo local em data/skins.json. IDs incompatíveis
são recusados pelo binding antes de qualquer escrita, inclusive em perfis INI antigos.
O modelo e a faixa de desgaste são determinados pela skin escolhida.

## Facas e custo de atualizacao

Em **Facas** (lista da esquerda), escolha o modelo e depois a pintura na grade.
O catalogo inclui 19 modelos com caminhos de recursos conhecidos e pinturas
compativeis; fases Doppler aparecem separadas. O perfil de faca vale para T/CT
e continua sendo usado depois de alterar a definicao da entidade. Nesta revisao,
o teste solicitado e Karambit Doppler Phase 2 (modelo 507, pintura 419).

A regeneracao global foi retirada. Apenas a arma com mudanca tem seu cache de
materiais invalidado pela API nativa e recebe a notificacao individual. O modelo
em primeira pessoa tambem participa da chave do cache: se for criado depois,
recebe uma atualizacao. Valores iguais nao sao reescritos; a verificacao detalhada de uma
aparencia aplicada e feita a cada segundo, com verificacoes rapidas entre elas.
Os perfis/catalogo ficam em memoria e a consulta por ID usa busca binaria.
As copias de memoria internas mantem verificacao de paginas e SEH, sem chamar
ReadProcessMemory/WriteProcessMemory para copiar dentro do proprio processo.

O modelo selecionado e solicitado pelo sistema de recursos e a troca ocorre em
uma atualizacao posterior, sem loop de espera. Isso nao garante ausencia de um
custo de carregamento inicial: a API nativa ainda pode executar trabalho nessa
solicitacao. O programa nao aguarda fences nem conclui compressao de textura.
`--status` separa tempo de varredura e de notificacao de material; o tempo nativo
na CPU nao mede o custo GPU que pode ocorrer posteriormente.

O script de inicio verifica memoria disponivel antes de abrir o jogo. Apos um
incidente registrado de memoria virtual insuficiente, passou a exigir 3 GiB de
RAM e 11 GiB de memoria virtual livres para o teste. Ele nao fecha outros
programas nem altera configuracoes do Windows/WSL. O teste final de FPS da ultima
revisao fica pendente ate haver memoria disponivel suficiente.

## Interface do menu

O menu e desenhado com GDI+ em `internal/ui/` (sem controles filhos, sem hooks de
renderizacao): `MenuModel.hpp` guarda o rascunho e as regras, `MenuView.cpp` desenha
e trata mouse/teclado, e `NativeMenu.cpp` publica na sessao e salva o INI.

- Três colunas. **Esquerda**: todas as armas agrupadas (Pistolas, SMGs, Rifles, Pesadas,
  Facas, Luvas, Agentes), com a skin ativa de cada uma em laranja; em Facas/Luvas os itens
  são os modelos. **Meio**: busca e grade de skins da arma (digite para buscar, Esc limpa).
  **Direita**: a skin escolhida, um chip de estado ("Aplicado no jogo", "Arma não equipada",
  "Só em mapa local"...), o desgaste (slider na faixa da skin; FN/MW/FT/WW/BS abaixo dele
  são clicáveis), o **Padrão (seed)** de 0 a 1000 (-/+, digitar no campo com Enter, setas
  ajustam, ou o dado para aleatório) e **Remover skin**.
- **Tudo vale na hora**: clicar numa skin, condição, padrão, StatTrak ou adesivo publica e
  salva no INI; o slider aplica ao soltar. Não há botão Aplicar.
- **StatTrak™** (armas e facas): liga/desliga e o numero do contador (`StatTrak` no INI,
  -1 = desligado). So em skins que existem como StatTrak: nas outras o jogo nao mostra o
  contador e o menu deixa a opcao indisponivel (`python tools/gen_stattrak.py`).
  O contador sobe sozinho: cada abate seu (lido dos contadores da partida/round do
  seu controlador) vai para a arma na mao, se ela tiver StatTrak ligado, e e salvo no
  INI. So conta no seu PC; `--status` mostra `statTrakCredits`. **Adesivos** (so armas de fogo): cinco slots com a arte do adesivo; clicar num slot troca a
  grade do meio pelos 12 mil adesivos do jogo (busca por nome; **Nenhum** remove).
  Salvos como `Stickers=id,id,id,id,id`. O catalogo vem de `python tools/gen_sticker_catalog.py`.
  **Posição (qualquer arma de fogo)**: com um slot com adesivo aberto aparece a fileira ◀ ▶, ▲ ▼ e ↺ ↻;
  os limites e os slots vêm da marcação do próprio modelo (`python tools/gen_weapon_markup.py` →
  `WeaponMarkup.hpp`). Slots que o modelo não marca (ex.: o 5º da AK) aparecem como "livre": usam
  a âncora de outro slot (`sticker slot N schema`) e começam no meio da área; passo 0,005 e 15° (Shift: 0,02 e 5°); **Centro** volta à posição
  padrão do slot. Grava `StickerPlacement=x:y:graus,...` (um por slot). Cerca de
  0,05 em x equivale à largura de um adesivo. Cada combinação de adesivos/posições usa uma
  chave de desgaste própria (±0,001..0,00n), para o material em cache do jogo não reutilizar
  adesivos antigos (`--status` mostra `stickerWearKey`). `OfflineLauncher.exe --reload` relê o INI
  com o jogo aberto.
- **Chaveiro** (armas de fogo): o chip ao lado de **Remover skin** abre os chaveiros do jogo na grade
  do meio (`python tools/gen_keychain_catalog.py` → `KeychainCatalog.hpp`; arte opcional em
  `thumbs/keychains/<id>.png`). Com o seletor aberto, a fileira de posição move o chaveiro
  (◀ ▶ = próximo ponto de fixação ao longo da arma, ▲ ▼ = ponto acima/abaixo; **Padrão** volta à
  posição do jogo). Os pontos são os centros das superfícies de chaveiro do próprio modelo. Salvo como `Keychain=id:seed:x:y:z`.
- **Céu** (barra de título): troca o céu do mapa por um dos 19 céus do jogo (Dust II, Mirage,
  Nuke, Vertigo, Noite chuvosa, Pôr do sol, Preto...). Aplica na hora, vale em todos os mapas e
  fica em `[Sky] Id=` no INI; **Original do mapa** desfaz. Só muda o céu visível: a iluminação
  continua a do mapa. Por dentro: material de `C_EnvSky::m_hSkyMaterial` (carregado pelo
  `ResourceSystem013` e pelo `VMaterialSystem2_001`) e o callback `SkyStateChanged` da entidade;
  `--status` mostra `skyState` (2 = aplicado), `skyEntities` e `skyUpdates`.
- **Presets CT e T**: o seletor **CT | T** na barra de titulo escolhe qual preset voce
  edita; no jogo vale o da sua equipe atual. CT fica em `[Weapon<id>]` no INI, T em
  `[T_Weapon<id>]` (na primeira vez, o T comeca igual ao CT). Agentes ficam na propria equipe.
- Armas que saem da sua mao (largadas, ao morrer, pegas por outro jogador) voltam ao
  visual padrao; `--status` mostra `weaponsRestored`.
- So o seu proprio jogador recebe as skins: quando voce morre e a camera segue outro
  jogador, o controlador confirma que o pawn nao e seu e nada e aplicado nele.
- As miniaturas vem de `data/thumbs/<arma>_<paint>.png`. Gere-as uma vez com
  `python tools/fetch_skin_thumbs.py`; sem elas os cartoes mostram "sem imagem".
  A DLL procura `thumbs/` ou `data/thumbs/` subindo a partir da propria pasta.
- `build-local/bin/Release/ui_preview.exe` abre a mesma janela sem o jogo (perfis so
  em memoria), util para mexer no visual. Ex.: `ui_preview.exe --team T --weapon 7 --enable --skin 180`;
  `--bench` mede a pintura e grava `ui_bench.txt`.
- `internal/ui/SkinRarity.hpp` e gerado por `python tools/gen_skin_rarity.py`.
- Depois de uma atualizacao do jogo, `python tools/gen_skin_catalog.py` acrescenta ao
  catalogo os pares arma/acabamento novos do `pak01_dir.vpk` instalado (nome, desgaste
  e modelo antigo vem do proprio jogo; entradas existentes nao mudam). Rode depois
  `gen_skin_rarity.py`. A lista de equipamentos fica em `internal/ui/MenuModel.hpp`.


## Correcao do inicio online — 2026-11-18

O launcher agora usa Steam e detecta tanto -insecure quanto --insecure, inclusive
quando a Steam acrescenta uma dessas opcoes salvas. Nesse caso interrompe antes
de carregar a DLL e informa como corrigir. A falha de assinaturas foi reproduzida
tambem em um processo sem a DLL, com --insecure salvo nas opcoes Steam. O usuario
removeu a opcao; no processo novo a busca Deathmatch iniciou com a DLL carregada.

Os patches inline foram retirados: a integracao usa uma copia propria da tabela
de callbacks da instancia Source2Client; os corpos das funcoes originais ficam
intactos. Entrada usa APIs publicas SDL na thread principal e o loop Win32. Parar
restaura a tabela original e a captura do mouse, mantendo a DLL/copia residentes
para chamadas em andamento. O menu conserva os perfis existentes.
