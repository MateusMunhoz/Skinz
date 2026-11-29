# Resumo do projeto — CS2 Offline SkinChanger

Documento da implementação atual em `internal/`, conferido em 15/11/2026.

## Objetivo e escopo

Aplicação C++17 para Windows x64 que altera a aparência de armas dentro do CS2.
O projeto gera uma DLL interna, um carregador e uma prévia independente do menu.
Suporta AK-47, M4A4, M4A1-S, AWP, Glock-18, USP-S, Desert Eagle e 19 modelos de faca.
As alterações incluem pintura, desgaste e seleção de modelo conforme o catálogo.
Não adiciona itens ao inventário Steam; não inclui luvas, agentes ou adesivos.
A implementação está vinculada aos binários específicos da versão 1.41.9.7, build 14197.

## Organização das pastas

| Caminho | Responsabilidade |
| --- | --- |
| `internal/` | Implementação ativa da DLL e componentes compartilhados. |
| `internal/cs2/` | Carregador, integração com o motor, catálogo e validações do jogo. |
| `internal/instrumentation/` | Sessão, acesso à memória e aplicação de propriedades. |
| `internal/ui/` | Modelo do menu, desenho, interação e prévia independente. |
| `internal/overlay/overlay.h` | Contratos dos exports e estruturas de diagnóstico. |
| `data/` | Dados locais e miniaturas utilizadas pelo projeto. |
| `vendor/minhook/` | Dependência usada para interceptar callbacks e entrada. |
| `tools/` | Scripts de miniaturas, raridades e diagnóstico. |
| `docs/` | Validação, referências e documentação técnica. |
| `research/` | Fontes e materiais de pesquisa; não é a implementação ativa. |
| `archive/v1/` | Versão anterior preservada. |
| `build-local/`, `build-remote/` | Diretórios de compilação das variantes. |

## Fluxo de execução

1. Um script inicia o jogo ou verifica a sessão já aberta e executa o carregador.
2. `OfflineLauncher.exe` localiza o CS2 e a DLL correspondente à sua pasta.
3. O carregador usa `LoadLibraryW`, por uma thread remota, para carregar a DLL.
4. `Bootstrap.cpp` agenda a inicialização fora do trabalho principal de `DllMain`.
5. `CS2Integration.cpp` valida processo, módulos, build e janela do jogo.
6. A integração configura a sessão, instala os hooks e inicia o menu.
7. O usuário edita um rascunho e clica em **Aplicar e salvar**.
8. O perfil é publicado; a fase apropriada do motor aplica as propriedades.
9. A atualização visual ajusta modelos, atributos e materiais quando necessário.

## Carregador e inicialização

`internal/cs2/loader.cpp` implementa `OfflineLauncher.exe`.
Ele verifica o arquivo PE da DLL e encontra seus exports sem executá-la localmente.
Recusa múltiplas instâncias do CS2 e uma DLL homônima carregada de outro caminho.
A inicialização pode ser solicitada pelo bootstrap e pelo carregador; ela é idempotente.
`Bootstrap.cpp` cria uma thread auxiliar para aguardar módulos e tentar inicializar.
O menu também possui uma thread própria para sua janela e processamento de mensagens.
As atualizações cosméticas são executadas no callback da thread do motor.

## Integração com o motor

`CS2Integration.cpp` coordena inicialização, callback de frame e atualização visual.
O hook chama a função original antes de encaminhar a fase para o binding.
`CS2Bindings.cpp/.hpp` adapta as interfaces genéricas às estruturas desta build.
O binding valida módulos e pontos de integração antes de aceitar a inicialização.
`Build14197.hpp` reúne os dados específicos da versão suportada.
`Offsets.hpp` contém deslocamentos de campos e referências globais.
O binding permite atualizações na fase de fim da atualização de rede e na thread esperada.
Também confere a sessão, o jogador, a identidade das entidades e a propriedade das armas.
`CS2EngineAccess.hpp` liga esse contrato ao gerenciador genérico de propriedades.

## Sessão e propriedades

`InstrumentationSession` mantém configuração, perfis publicados e último relatório.
A interface publica cópias dos perfis; o motor consome essa configuração durante o update.
Atualizações simultâneas são rejeitadas; a limpeza coordena chamadas em andamento.
`ItemPropertyManager` percorre as armas do jogador e seleciona o perfil correspondente.
Perfis inválidos ou incompatíveis são recusados antes da aplicação.
O gerenciador compara valores, evita escritas iguais e verifica o resultado das alterações.
Em falhas de escrita, tenta restaurar os valores anteriores e informa o resultado.
Uma falha na atualização visual pode deixar propriedades escritas e aparência pendente.
`ItemProfile` contém ativação, Paint Kit, desgaste, seed, StatTrak, modelo e definição da faca.
Seed e StatTrak existem no núcleo; o menu atual usa os padrões zero e -1.

## Acesso à memória

`WindowsProcessMemory` lê e escreve dentro do próprio processo da DLL.
Confere páginas e permissões, verifica limites e usa SEH para tratar falhas de acesso.
Um cache de páginas é mantido somente durante cada varredura para reduzir consultas.
Essas verificações não substituem a validação de identidade e vida útil das entidades.

## Aparência, facas e desempenho

`AppearanceAttributes.hpp` confere se os atributos cosméticos correspondem ao perfil.
`KnifeModels.hpp` relaciona os modelos de faca aos recursos usados pelo motor.
A integração solicita recursos de modelo e adia sua aplicação para uma atualização posterior.
A troca visual considera a arma no mundo e os nós associados ao modelo em primeira pessoa.
A atualização invalida os materiais da arma alterada e chama a notificação individual.
`AppearanceBudget.hpp` limita tentativas e memoriza aparências já aplicadas.
A chave inclui identidade da arma, valores e nós visuais para distinguir entidades recicladas.
As varreduras ocorrem no máximo dez vezes por segundo.
O orçamento espaça tentativas globais em um segundo e por chave em dois segundos.
Após sucesso, a conferência detalhada é espaçada em aproximadamente um segundo.
Os contadores medem trabalho na CPU; não representam diretamente o custo posterior na GPU.

## Menu, catálogo e persistência

`NativeMenu.cpp` cria uma janela Win32 filha da janela do jogo e controla seu ciclo de vida.
O desenho usa GDI+; a interface atual não usa ImGui nem hooks de renderização DX11/Present.
`MenuModel.hpp` guarda seleção, busca, rascunho, validação e ações do usuário.
`MenuView.cpp/.hpp` desenha a interface e converte mouse e teclado em ações do modelo.
**Insert** alterna a visibilidade; fechar o painel apenas o oculta.
`CS2Input.cpp` coordena captura do mouse via SDL3 para permitir interação com o menu.
`SkinCatalog.hpp` contém o catálogo compilado com nomes, compatibilidade, modelo e desgaste.
O catálogo determina automaticamente o modelo antigo/novo e limita o desgaste da skin.
`SkinRarity.hpp` fornece informações de raridade para a apresentação dos cartões.
Miniaturas são procuradas em `thumbs/` ou `data/thumbs/`; ausências têm indicação visual.
Somente **Aplicar e salvar** publica o rascunho e grava `OfflineSkins.ini` junto à DLL.
Sem configuração salva, os perfis começam desativados.
`PreviewMain.cpp` gera `ui_preview.exe`, que abre o mesmo menu sem o jogo e sem persistir perfis.

## Scripts e variantes

`IniciarOffline.ps1` verifica memória, abre `de_dust2` em janela e chama o carregador.
Por padrão adiciona `-insecure`; `-SemInsecure` remove esse argumento.
`IniciarRemoto.ps1` usa a build experimental e verifica `-allow_third_party_software`.
`CarregarMod.cmd` é o atalho para esse script.
Os scripts exigem pelo menos 3 GiB de RAM e 11 GiB de memória virtual livres ao iniciar o jogo.
A build padrão exige sessão local loopback, conectada e validada.
A opção `CS2_ALLOW_REMOTE_COSMETICS=ON` aceita sessões remotas validadas.
Essa opção não comprova compatibilidade com VAC, Trusted Mode ou servidores oficiais.

## Compilação, testes e ferramentas

Pré-requisitos: Windows x64, Visual Studio C++/SDK, CMake 3.24+ e MinHook incluído.

```powershell
cmake -S . -B build-local -A x64
cmake --build build-local --config Release -- /m:1 /nr:false
ctest --test-dir build-local -C Release --output-on-failure
```

Os binários ficam em `build-local/bin/Release/` na configuração acima.
`core_tests` verifica propriedades, memória simulada e coordenação da sessão.
`binding_tests` verifica regras do binding, entidades, fase e comportamento cosmético.
`menu_model_tests` verifica as regras de edição e publicação do menu.
`lifecycle_tests` verifica contratos e comportamento de ciclo de vida da DLL.
`memory_benchmark` mede o adaptador de memória; não mede FPS do jogo.
`fetch_skin_thumbs.py` obtém miniaturas; `gen_skin_rarity.py` gera dados de raridade.
`diagnose_cs2.py` coleta informações de diagnóstico por leitura, sem escrever no jogo.

## Diagnóstico e encerramento

`OfflineLauncher.exe --status` consulta estado, build, sessão, contadores e tempos.
`OfflineLauncher.exe --stop` solicita a parada das atualizações e o fechamento da interface.
A DLL e os módulos usados pelos callbacks ficam fixados até o encerramento do processo.
Para reativar após parar ou carregar outra compilação, é necessário reiniciar o jogo.
Atualizações do CS2 podem invalidar os bindings e exigir uma revisão específica.
Histórico de validações e limitações: `docs/VALIDACAO.md`; créditos: `THIRD_PARTY_NOTICES.md`.
