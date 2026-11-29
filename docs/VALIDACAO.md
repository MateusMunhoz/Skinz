# ValidaÃ§Ã£o da nova base â€” 15/11/2026

- Build Release x64 passou.
- CTest: 3/3 conjuntos passaram (cosmetic_core, cs2_build, lifecycle).
- Testes herdados cobrem escrita/rollback, memÃ³ria invÃ¡lida, serial/propriedade,
  fase/thread, atributos cosmÃ©ticos, seleÃ§Ã£o de modelo HUD e orÃ§amento de retry.
- O teste de ciclo de vida carrega a DLL em host controlado e confirma recusa da
  entrada automÃ¡tica fora de cs2.exe; depois testa explicitamente a interface
  nativa, sete opÃ§Ãµes de arma, Insert via mensagens sintÃ©ticas, supressÃ£o de
  repetiÃ§Ã£o de tecla, parada e restauraÃ§Ã£o do procedimento de janela.
- O teste de UI nÃ£o executa rotinas nativas do CS2 nem certifica aparÃªncia/FPS.
- A nova sequÃªncia de inicializaÃ§Ã£o/menu ainda nÃ£o foi conferida visualmente em
  uma partida local. Compatibilidade dos fingerprints Ã© especÃ­fica da build 14197.

NÃ£o hÃ¡ teste de troca de inventÃ¡rio Steam ou execuÃ§Ã£o em servidores remotos.

## Correção de compatibilidade de pintura — 15/11/2026

O INI da sessão reportada continha Paint=36 para arma 1 (Deagle) e 7 (AK).
O snapshot CSGO-API identifica 36 como Tec-9 Ossified, 37 como Deagle Blaze,
527 como Deagle Kumicho Dragon. O catálogo declara Blaze com legacy_model=false.
A confirmação anterior checava atributos/malha, mas não a compatibilidade da
pintura com a arma. Isso permitia reportar sincronização de uma combinação inválida.

Correções: catálogo local de 360 combinações para as sete armas; escolha por nome;
ID somente leitura; modelo automático e desgaste limitado à faixa da skin.
O binding também recusa combinações incompatíveis antes de qualquer escrita.
O INI original foi preservado como OfflineSkins.before-compatible-paints.ini;
o teste solicitado usa Deagle Blaze 37, wear 0.01, modelo novo. Perfil AK36 desativado.

Testes adicionados: rejeição de Deagle/AK36 sem escrita, modelo/wear de Blaze e
Asiimov, seletor de Deagle Blaze no menu. A confirmação de textura em uma arma
renderizada ainda depende do teste dentro do CS2; atributos não equivalem a pixels.

REA: o diagnóstico encontrou registro alinhado, mas nenhuma ferramenta REA ligada
à sessão e nenhum motor nativo disponível. Não houve instalação/reconfiguração.
A identificação de compatibilidade veio do INI, código e catálogo público, não de
uma decompilação REA. O dump de leitura não encontrou pawn válido antes de o jogo
ser encerrado. Não foi inferida falha de material a partir desse dump incompleto.

### Teste intermediário com ID correto

No processo 33116, a Deagle equipada apresentava Paint=37, atributos 6=37,
7=0 e 8=0.01, meshMask=1, mas a captura continuava sem textura Blaze. A
incompatibilidade de ID não era toda a falha. No vtable da Deagle instalada,
slot 110 aponta para RVA 0x820AD0 (não a atualização esperada pela referência),
enquanto slot 113 aponta para 0x81B080. Desmontagem local com pefile/Capstone
mostrou nessa função o manipulador base, teste flags&1, chamada 0x7FD820 e
notificações adicionais. A sequência inclui agora 0x81B080(this,1), protegida
por fingerprint e verificação do intervalo do objeto. Observações locais,
não Evidence REA. A confirmação de pixels da nova sequência ainda está pendente.

### Confirmação visual final

Processo local 33468, build 14197, argumentos -insecure -novid -windowed +map de_dust2.
DLL do caminho canônico build-local/bin/Release carregada após reconstrução.
Comprada Desert Eagle por $700 no menu local. Fora do menu de compra, ao
inspecionar com F, a captura mostrou o corpo preto com chamas amarelas/laranjas
na arma empunhada: textura Blaze visível, não somente troca de geometria.
Status: integration=1, uma tentativa/uma atualização, refreshFailures=0.
Isso confirma Deagle Blaze 37 nesta sessão. Outras skins, troca de mapa e todas
as armas não foram verificadas visualmente nesta passagem. FPS não foi medido.

O percurso agora atualiza atributos e malha, chama o callback individual da arma
compatível com a build (flags=1) e depois a regeneração geral já existente, sob o
mesmo orçamento de frequência. Nenhuma chamada nativa foi executada por uma
thread remota do carregador; as atualizações permanecem no callback do motor.

## Performance e facas — 15/11/2026

Removida a chamada global RegenerateSkins, conservada somente a notificacao
individual cuja pintura Blaze foi validada na revisao anterior. Ha cache de
aparencia por handle completo, parametros e modelo desejado; a auditoria completa
ocorre no maximo uma vez por segundo em estado sincronizado. Cada campo de
fallback e escrito somente se diferir. O acesso interno usa copia protegida por
SEH depois de conferir todas as paginas, mantendo rejeicao de guard/noaccess.

Benchmark local antes/depois, 100000 leituras de oito bytes: 83071 us antes;
40928/41904 us depois. E um benchmark de CPU/acesso a memoria, nao de FPS/GPU.

Adicionado perfil canonico de faca 42, compartilhado por faca T59, CT42 e faca ja
substituida. O catalogo inclui modelo, pinturas e fases. Antes de alterar a
entidade, solicita-se o recurso e aguarda-se a proxima fase por adiamento, sem
loop de espera. SetModel RVA 0x95F8C0 e UpdateSubclass 0x208DE0 foram localizados
por assinaturas e inspecionados no binario instalado com ferramentas locais.
As chamadas validam fingerprints. Modelo/subclasse so sao alterados ao mudar a
definicao desejada; a malha e atualizada via API nativa.

3/3 conjuntos passaram, incluindo perfis T/CT/depois da troca, ID invalido,
fingerprint divergente, seletor Karambit Doppler419, preservacao de guard pages
e cache/orcamento de regeneracao. A confirmacao visual e medicao dentro do CS2
desta revisao ainda estao pendentes neste ponto do registro.

Dados de modelos/hashes: referencia primaria
https://github.com/X0reca/cs2-internal/blob/main/Internal/skin/skin_changer.cpp
Nenhum algoritmo desse arquivo foi copiado. Foram usados IDs, hashes e caminhos
de recursos; sua sequencia de alocacao/reescrita/regeneracao nao foi importada.

### Retomada e incidente de memoria

A copia anterior de OfflineSkinChanger.dll era de 05:08:41; os fontes do ultimo
cache de paginas eram de 05:12:15. Na retomada confirmou-se que esse ultimo ajuste
ainda nao estava no binario. Foi recompilado e os 3/3 conjuntos passaram novamente,
incluindo um teste de cache por varredura: duas leituras na mesma regiao exigem
uma consulta, e uma protecao PAGE_NOACCESS na varredura seguinte nao usa metadados
obsoletos. O cache e local a thread, expira ao terminar cada Update e conserva SEH.

Benchmark retomado: 100000 leituras verificadas 42419 us; as mesmas leituras numa
varredura com cache 1016 us, uma consulta de paginas. Isso nao mede FPS ou GPU.
A DLL atual incorpora o cache; o teste ao vivo dessa ultima revisao permanece pendente.

No teste anterior do processo 3284, a captura mostrou o modelo Karambit equipado;
a tentativa de inspecao foi interrompida por entrada do usuario. Status observado
registrou 2 notificacoes de material e 0 falhas apos 427 varreduras; ainda havia
varreduras de aproximadamente 20 ms e pico de 155 ms antes do cache por fase.
Nao foi atribuida melhora de FPS nem confirmacao visual detalhada de Phase 2.

O log System registrou Event ID 2004 (Resource-Exhaustion-Detector) em 15/11/2026
05:12:21: memoria virtual insuficiente; cs2.exe PID3284 com 8943247360 bytes e
vmmemWSL PID1916 com 7449198592 bytes. Tambem houve evento em 04:47:16 com CS2.
O Windows informou ultimo boot em 12/11, sem reinicializacao nesse intervalo.
Isso e evidencia de pressao de memoria do sistema na hora do fechamento, nao
prova de que o plugin seja a unica causa ou de que nao haja vazamento no jogo.

Na retomada havia aproximadamente 2 GiB de RAM e 7.9 GiB virtuais livres.
Nao se reabriu o jogo nesse estado nem foram encerrados aplicativos/WSL.
O script recebeu uma verificacao previa de memoria (3 GiB fisicos e 11 GiB
virtuais livres), motivada pelos eventos reais, para evitar repetir o teste com
pouca margem de commit. Nao houve alteracao de pagefile ou configuracao do WSL.


## 2026-11-15 — pintura da faca e cliques no menu incorporado

Problema reproduzido no fluxo antigo: definição, atributos 6/7/8 e máscara de
malha podiam coincidir com o perfil sem que o material tivesse sido reconstruído.
A inspeção local com pefile/Capstone do client.dll SHA-256
`99a6720b29d8b477d55f0a2d7fd4333b5df13f354ba723804e996bead1231aa8`
mostrou que `regenerate_weapon_skins` em RVA 0x825490 chama 0x14E0A90
com RCX=entidade+0x610 e DL=1 antes da atualização dos materiais. A chamada
individual anterior a 0x81B080 não executava essa invalidação nesse caminho.
REA abriu e identificou o PE, mas não tinha provedor nativo configurado;
a desmontagem mencionada aqui veio das ferramentas locais, sem Evidence de análise REA.

Correção: invalidar o componente da arma alterada pela função nativa verificada,
seguido de RefreshWeapon(arma,1). Não se chama a regeneração global nem se limpa
manualmente um vetor interno. Mantidos limites de 1 s global e 2 s por chave,
inclusive em falhas. Nós e seriais dos modelos visuais integram a chave para
que um modelo em primeira pessoa criado depois também receba atualização.
O layout do HUD difere do da arma: não chamar seu suposto accessor em +0x1268.

O teste também encontrou captura Win32 retida no pai do painel. GameProcedure
agora libera a captura no thread dono e encaminha mensagens de mouse recebidas
pelo pai, convertendo coordenadas para o filho. O teste de ciclo de vida reproduz
captura no pai e verifica seleção da linha AK no painel escalado.

Validação da DLL final em de_dust2 local, -insecure, build 14197, PID 37912:
- Seleção e Aplicar pelo mouse: M9 Bayonet / Gamma Doppler Phase 2 (570) →
  Fade (38), com a lâmina rosa/dourada observada na tela.
- Seleção e Aplicar de volta a 570, com a lâmina verde observada na tela.
- Modelo 508 e pintura 570 restaurados no INI; demais perfis preservados.
- Antes da edição, 2 tentativas/2 sucessos; após Fade, 3/3; após retorno, 4/4.
  Zero falhas. O contador permaneceu estável entre mudanças enquanto centenas
  de varreduras adicionais ocorreram. Não houve reconstrução por frame.
- Build Release e quatro grupos CTest passaram, incluindo regressões para
  fingerprint do invalidator, HUD tardio/serial reciclado e captura do pai.

A inspeção visual comprova estas duas pinturas na M9 nessa sessão, não todas as
combinações de faca. Tempos de CPU/status não equivalem a medição de FPS ou GPU.


## 2026-11-15 — teste singleplayer sem exigir -insecure

A pedido do usuário, IsCS2Process agora valida somente o executável cs2.exe;
retirada a exigência do argumento -insecure. IniciarOffline.ps1 mantém seu padrão
e oferece -SemInsecure para abrir o mesmo mapa local sem esse argumento.
Não foram adicionados técnicas de ocultação, assinaturas ou desvios de VAC/Trusted Mode.

O binding passou a bloquear escritas fora de sessão local, também no modo antigo.
Evidência estática local pefile/Capstone em engine2.dll SHA-256
`dcb5fe13f60f0db9faa365c7b48c3ca107ce56783748bf9ed9ca41fd892af63c`:
- global CNetworkGameClient em 0x9AFB30, sign-on em +0x230;
- RTTI .?AVCNetworkGameClient@@: COL de offset zero em 0x632048,
  vtable principal em 0x5D0760;
- cl_net_printsummary, trecho 0x6D437, compara byte +0x29E e escolhe a mensagem
  'No engine network summary data available -- running in loopback mode'.
Esse trecho tem fingerprint de 20 bytes validado antes da instalação dos hooks.
REA forneceu a identidade do PE; análise profunda seguiu por ferramentas locais,
pois não havia provedor nativo configurado. Nenhum Evidence REA de desmontagem é alegado.

IsLocalSession exige vtable exata, sign-on 6 e loopback == 1. TryBeginUpdate
confere isso antes de qualquer escrita do gerenciador. Status expõe localSession;
o menu indica espera/bloqueio fora de loopback. O guard não descarrega a DLL nem
atesta ausência de VAC, e não permite inferir Trusted Mode a partir dos argumentos.

Release e 4 grupos CTest passaram. Casos de regressão cobrem cliente nulo,
ponteiro inválido, vtable diferente, sign-on incompleto, loopback 0/2 e transição
local→remoto depois de uma aplicação: nenhum desses casos efetuou escrita.

Teste real PID 36992: comando -novid -windowed +map de_dust2, sem -insecure e
sem -allow_third_party_software. Carregador confirmou integration=1, build=14197,
localSession=1; 2 atualizações cosméticas com 0 falhas. Menu observado dentro do
jogo. O usuário passou a interagir com ele; não alterei suas seleções. A captura
final mostra o menu, sem validar visualmente a textura desta sessão específica.
Esse teste não estabelece se o próprio motor ativou internamente modo desprotegido.


## Execucao em threads existentes — 15/11/2026

O carregador passou a usar um hook WH_CALLWNDPROC temporario, restrito a thread
que possui a janela selecionada. Start, Status e Stop usam um protocolo fixo de
mensagens/memoria compartilhada; nao recebem ponteiros de funcoes ou shellcode.
Foram removidos CreateRemoteThread e a copia de parametros para memoria remota.
DllMain apenas desativa notificacoes de threads; nao inicia um worker.

O menu nasce na thread dona da janela e utiliza o loop do host. O GDI+ usa
SuppressBackgroundThread e NotificationHook/NotificationUnhook nesse loop.
O encerramento destroi o painel, libera a view na thread dona e restaura o
procedimento da janela, sem enviar WM_QUIT ao host. Chamadas de inicializacao
do menu em outra thread sao recusadas. A atualizacao cosmetica conserva o
callback de fase do motor e seus controles existentes.

Validacao automatizada: host filho controlado, com a janela na thread primaria
criada junto ao processo; comandos entre processos confirmam executionThread
igual a essa thread, recusa de inicializacao fora de cs2.exe, estado, comando
invalido, parada e recuperacao apos timeout. O teste de ciclo de vida verifica
a afinidade do painel, Insert, selecao de skins, limpeza e ausencia de WM_QUIT.
Timeout informa resultado desconhecido; o mapeamento continua valido enquanto
um callback ja em execucao o mantiver aberto.

Esta revisao exige reiniciar qualquer CS2 que ja tenha uma DLL anterior carregada.
O teste desta nova forma de carregamento dentro do CS2 e a medicao de FPS ainda
estao pendentes; o teste em host controlado nao certifica esses resultados.

Resultado final: Release x64 recompilada em build-local (modo local) e
build-remote (configuracao remota ja existente). CTest passou 5/5 conjuntos em
cada configuracao: menu_model, cosmetic_core, cs2_build, lifecycle e window_commands.

Referencias da API:
- https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowshookexw
- https://devblogs.microsoft.com/oldnewthing/20180926-00/?p=99825
- https://learn.microsoft.com/en-us/windows/win32/api/gdiplusinit/ns-gdiplusinit-gdiplusstartupinput

## 2026-11-18 — binding 14198 e preflight

A build instalada mudou para 1.41.9.8. O binding ativo agora usa Build14198.hpp;
os globais e funcoes foram reconferidos em analise estatica local. Release x64
local e remota compiladas, seis grupos CTest aprovados em cada configuracao e
--check aprovado contra os arquivos instalados. O carregador agora verifica os
arquivos antes de carregar a DLL. O teste no jogo permanece pendente por memoria
disponivel abaixo dos limites existentes. Operacao online/VAC nao verificada.
Evidencia detalhada: ../research/build14198/VALIDATION.md.


## 2026-11-18 — falha de assinaturas: teste real

Patches inline retirados de client/SDL; tabela propria de callbacks e APIs SDL
publicas agora usadas. MinHook removido da build ativa. Sete grupos CTest passam
em ambas as configuracoes. A mesma falha apareceu sem a DLL: Steam adicionava
--insecure das opcoes salvas. O usuario removeu a opcao. O launcher agora inicia
pela Steam e detecta -insecure/--insecure antes de carregar a DLL.

PID 22852, revisao 14198, DLL ativa: a busca Deathmatch iniciou sem o dialogo de
assinaturas. Busca cancelada antes de entrar no servidor. Isso verifica o
bloqueio relatado nessa tentativa; nao verifica renderizacao de skins remotas
nem garante aceitacao futura por VAC. Detalhes: research/build14198/VALIDATION.md.
