# Fire4Nix — continuidade técnica (14/12/2026)

Este documento preserva o estado confirmado do projeto para retomar o trabalho sem depender do histórico de conversas. Não substitui os relatórios de build nem transforma resultados de CI em validação no R36H físico.

## Ponto de partida

- Repositório: https://github.com/Baltdh/Fire4nix
- Branch-base desta revisão: `codex/r36h-runtime-loader-provenance-20261031`
- Commit-base auditado: `0b8cbca7de93b6843d3f038e0a3dde1a72b66eb9`
- Branch de continuidade: `codex/fire4nix-continuation-20261214`
- PRs relevantes: #189, #190, #191.
- Teste físico no R36H: **adiado**. O responsável não está com o aparelho; não solicitar nem pressupor testes de hardware nesta fase.

## Evidências verificadas no GitHub

Na execução do commit `0b8cbca7de93b6843d3f038e0a3dde1a72b66eb9`, em 10/12/2026:

- Workflow `WPE WebKit real headless ARM64 integration`, run `48489342584`: **success**.
  - Host Debian ARM64.
  - Testes de contrato, compilação do launcher ARM64, carregamento de fixtures locais/data URI e backend Wayland com Weston headless passaram.
  - Isso valida o cenário de CI/headless; não valida Mali/EGL no R36H.
- Workflow `Fire4Nix ARM64 staged WPE GPU process profile guard`, run `48489342534`: **success**.
- Workflow `Fire4Nix private WPE injected bundle and inspector launch paths`, run `48489342518`: **success**.
- Workflow `Fire4Nix WPE installed assets ARM64 runtime staging`, run `48489342431`: **success**.
- Workflow `Fire4Nix v0.86 ARM64 WPEPlatform candidate`, run `48489333460`: **success**.
- Workflow `Fire4Nix R36H first physical test package`, run `48489333314`: **failure**.
- Workflow `Fire4Nix assemble first experimental offline R36H Ports candidate`, run `48489342456`: **failure**.

## Bloqueios confirmados

### 1. Artefato WPE fixado não existe mais

O workflow `.github/workflows/r36h-first-physical-test-package.yml` tenta baixar:

- Run ID fixo: `40033262653`
- Artefato: `Fire4Nix-R36H-Mali-EGL-Experimental`

A API do GitHub retornou `total_count=0` para os artefatos desse run. O job de 10/12 falhou na etapa **Download pinned ROCKNIX WPE 2.54.1 runtime artifact**; as etapas seguintes foram ignoradas.

Não corrigir isso apenas substituindo o ID por outro número. Primeiro deve existir uma execução ROCKNIX que produza o runtime esperado, com artefato atual, nome, digest e proveniência verificáveis.

### 2. O runtime ROCKNIX conhecido foi compilado sem Bubblewrap

O commit de origem registrado para o runtime antigo é `5623e79c8705e7b10882cccf280fb2cfdbedc1b7`.

Em `scripts/prepare-unified-rocknix-wpe2541.sh`, a configuração CMake contém explicitamente:

```
-DENABLE_BUBBLEWRAP_SANDBOX=OFF
```

A própria PR #191 documenta corretamente a redução de isolamento. Esse runtime não deve ser anunciado como adequado para navegação geral, credenciais, senhas ou dados financeiros.

A configuração upstream WPE em Linux define Bubblewrap como ON por padrão. Para produzir um runtime seguro, será necessário resolver e validar as dependências/paths de build e runtime de `bwrap`, `xdg-dbus-proxy` e `libseccomp`, habilitar o sandbox e auditar os caminhos absolutos gravados nos executáveis. Não basta trocar OFF por ON sem satisfazer os checks do CMake e sem empacotar/prover os helpers necessários.

Verificação adicional da receita ROCKNIX fixada em `3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb`: existe `packages/security/libseccomp/package.mk` (libseccomp 2.6.0, `PKG_DEPENDS_TARGET="toolchain"`), mas a árvore não contém receitas de `bubblewrap` nem `xdg-dbus-proxy`. O CMake do WebKit em cross-compilation exige explicitamente `BWRAP_EXECUTABLE` e `DBUS_PROXY_EXECUTABLE` como caminhos absolutos de runtime; também exige `Libseccomp`. Portanto, o próximo trabalho de código deve incluir receitas/compilação e staging dos dois helpers ARM64, além de libseccomp no SDK/closure, e só então reconfigurar o WPE com sandbox ON. Não apontar para `/usr/bin` do host: esses caminhos são compilados no WPE e precisam existir no console.

### 3. Limites dos testes aprovados

O CI headless ARM64 usa Debian e Weston virtual. Ele não prova:

- ABI completa contra o rootfs ROCKNIX instalado no R36H;
- funcionamento do EGL/Mali no aparelho;
- primeiro frame no LCD;
- estabilidade física;
- funcionamento real do sandbox no kernel/configuração do console.

Não marcar `R36H_INSTALLABLE=yes` nem chamar o pacote de release final até os gates correspondentes serem satisfeitos.

## Sequência de trabalho sem o R36H

1. Auditar a cadeia de PRs #186 → #189 → #190 → #191 e seus commits/diffs; não mesclar PRs apenas porque `mergeable=true`.
2. Corrigir a origem do artefato WPE: workflow reproduzível de build ROCKNIX que publique runtime completo e proveniência, sem IDs de runs antigos fixados no workflow consumidor.
3. Projetar e implementar build com Bubblewrap ON, incluindo dependências, paths relocáveis/compatíveis e auditoria dos helpers. Não enfraquecer o sandbox para fazer o build passar.
4. Atualizar testes de staging para validar explicitamente sandbox ON/OFF e bloquear a publicação de runtime de produção quando OFF.
5. Corrigir o workflow de empacotamento para consumir artefatos atuais pelo run/commit correspondente, validar nome, digest, SHA-256, arquitetura e proveniência, e falhar com mensagem objetiva quando não houver runtime válido.
6. Rodar testes unitários, shell, ELF e CI headless/ARM64. Evitar execuções caras repetidas; corrigir antes de disparar novas builds completas.
7. Atualizar README e documentação de release com estados separados: CI aprovado, runtime ROCKNIX aprovado, pacote de teste montado e teste físico pendente.

## Regra para a etapa física final

Somente quando o responsável estiver novamente com o R36H:
- instalar em ambiente controlado, preservando rollback;
- coletar diagnóstico de rootfs/kernel, EGL/Mali, Wayland, sandbox e processos;
- testar primeiro HTML local e renderização, depois HTTPS, navegação, teclado e controles;
- guardar relatório, versão, SHA-256 e commit exato do pacote testado.

**Estado geral em 14/12/2026:** há progresso real em CI ARM64/headless e no launcher, mas ainda não há artefato ROCKNIX atual comprovadamente empacotável com sandbox habilitado nem validação física. O teste no R36H permanece deliberadamente para o final.

## Atualização da auditoria — 16/12/2026

Esta seção registra verificações feitas na retomada de 16/12. Ela complementa o estado de 14/12 sem reclassificar resultados anteriores.

### Confirmações novas no repositório

- PR #192 continua aberta em draft, com base `codex/r36h-runtime-loader-provenance-20261031`, head `codex/fire4nix-continuation-20261214`, head atual `d2c8f6be23b5b27228c3e52c6db57cc6f029f522`; comparação Git informa 4 commits à frente e 0 atrás da base. Não foi mesclada.
- O workflow `.github/workflows/r36h-first-physical-test-package.yml` ainda contém o download direto do run antigo `40033262653` e do artefato `Fire4Nix-R36H-Mali-EGL-Experimental`. O workflow precisa ser substituído por uma cadeia de artefatos vinculada à execução/commit atual do build WPE, não por outro ID fixo.
- O script `scripts/prepare-unified-rocknix-wpe2541.sh` ainda define `-DENABLE_BUBBLEWRAP_SANDBOX=OFF`. Nenhuma alteração de código foi feita nesta retomada.
- A receita atual consultada no branch `next` de `ROCKNIX/distribution` declara libseccomp **2.6.1**, SHA-256 `501f66c667225d53791b97e1d7cf85ab764c297d04881f60f38f451c4b0ee1be`, dependência target `toolchain`. Isso difere da receita 2.6.0 na revisão ROCKNIX fixada usada na auditoria anterior; não misturar receitas de branches diferentes sem atualizar e fixar o commit do source tree.
- Os caminhos `packages/security/bubblewrap/package.mk`, `packages/network/xdg-dbus-proxy/package.mk` e `packages/security/xdg-dbus-proxy/package.mk` não foram encontrados no branch `next` do ROCKNIX durante esta consulta. A ausência de receita ainda precisa ser tratada no overlay/receitas do projeto, com revisão da convenção de dependências ROCKNIX.

### Requisito de segurança que muda a escolha da versão

- O upstream WebKit habilita Bubblewrap por padrão em Linux e, em cross-compilation, exige que `BWRAP_EXECUTABLE` e `DBUS_PROXY_EXECUTABLE` sejam caminhos absolutos de runtime; não se deve deixar CMake detectar executáveis do host. Referência: https://github.com/WebKit/WebKit/blob/main/Source/cmake/OptionsWPE.cmake e https://chromium.googlesource.com/external/github.com/WebKit/webkit/+/82220a2f11379d6f8a9b39ffecf311a9472721f2/Source/cmake/BubblewrapSandboxChecks.cmake
- A atualização Buildroot para Bubblewrap 0.12.0 corrige CVE-2026-87766, que afetava versões anteriores, remove suporte ao modo setuid e passa a exigir user namespaces. Também recomenda habilitar `CONFIG_USER_NS` no kernel. Não fixar versão antiga por conveniência; antes de selecionar 0.12.0, verificar a configuração e a versão efetiva do kernel ROCKNIX alvo. Referência: https://lists.busybox.net/pipermail/buildroot/2026-September/809772.html
- O Buildroot registra `xdg-dbus-proxy` como dependência runtime do sandbox; a receita 2026.11 usa versão 0.1.9 e GLib. Referência: https://fossies.org/diffs/buildroot/2026.08.2_vs_2026.11/package/xdg-dbus-proxy/xdg-dbus-proxy.mk-diff.html

### Próximo passo técnico obrigatório

Antes de escrever as receitas ou disparar build completo:

1. Fixar o commit exato da árvore ROCKNIX que será usada e auditar kernel config/header version, especialmente `CONFIG_USER_NS`, namespaces e seccomp; não presumir que o R36H suporta os requisitos de Bubblewrap 0.12.0.
2. Comparar as receitas upstream ROCKNIX/Buildroot para Bubblewrap, xdg-dbus-proxy e libseccomp com as convenções reais do build system ROCKNIX; registrar URLs, versões, hashes e dependências target/host.
3. Resolver o contrato de caminho absoluto dos helpers embutido pelo CMake. O caminho compilado precisa existir no runtime real do Fire4Nix; não pode apontar para o host nem pressupor um diretório variável do cartão. Se a instalação for relocável, será necessário um mecanismo explícito e testado de resolução no runtime, não apenas passar `$ORIGIN` ao CMake.
4. Só então criar/alterar receitas e o pipeline ROCKNIX de build/staging. Gate de publicação deve exigir sandbox ON, helpers AArch64 presentes e verificáveis, libseccomp resolvida e proveniência/hash completos.
5. Manter o pacote beta antigo classificado como sandbox desabilitado e diagnóstico restrito. Não publicá-lo como navegador seguro.

**Estado em 16/12/2026:** auditoria documental avançou; implementação do sandbox ainda não começou. A etapa seguinte é a auditoria de compatibilidade kernel/user namespaces e do contrato de caminhos, antes de qualquer build caro.


### Atualização da auditoria de compatibilidade ROCKNIX — 16/12/2026 (segunda passada)

A árvore ROCKNIX foi inspecionada recursivamente, evitando a suposição anterior de que as receitas de sandbox não existiam.

#### Resultado positivo: configuração de kernel RK3326

No commit ROCKNIX fixado pelo script WPE do Fire4Nix (`3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb`), o arquivo `projects/ROCKNIX/devices/RK3326/linux/linux.aarch64.conf` contém:

```
CONFIG_NAMESPACES=y
CONFIG_UTS_NS=y
CONFIG_IPC_NS=y
CONFIG_USER_NS=y
CONFIG_PID_NS=y
CONFIG_NET_NS=y
CONFIG_SECCOMP=y
CONFIG_SECCOMP_FILTER=y
```

A mesma configuração foi confirmada no HEAD ROCKNIX consultado em 16/12 (`0ecdf311d929cd4ec16941c97835e1a8ecf38583`). A árvore identifica o dispositivo R36S como `rk3326-gameconsole-r36s.dts`, derivado do grupo RK3326. Isso é evidência de suporte no config compilado; **não** prova que o kernel em execução no R36H habilita user namespaces para processos não privilegiados, nem que o sysctl/LSM/política de segurança permite usá-los.

#### Correção importante: receitas ROCKNIX existem no HEAD, mas não na revisão usada pelo build atual

No HEAD `next` ROCKNIX em `0ecdf311d929cd4ec16941c97835e1a8ecf38583`, as receitas estão nestes caminhos (não nos diretórios `packages/security/bubblewrap` ou `packages/network/xdg-dbus-proxy` pesquisados inicialmente):

- `packages/addons/addon-depends/flatpak-depends/bubblewrap/package.mk`
  - Bubblewrap 0.11.2
  - SHA-256 `3fc7b94dd133539365dc573fe79d207802ce433e6e34b791a8b1080b17803a28`
  - dependências target: `toolchain libcap Python3`
- `packages/addons/addon-depends/flatpak-depends/xdg-dbus-proxy/package.mk`
  - xdg-dbus-proxy 0.1.7
  - SHA-256 `232d2eb9b456fa1e307322da1bfeb4849eb410750a2a16a5de51ed2c2eb919e6`
  - dependência target: `toolchain glib`
- `packages/security/libseccomp/package.mk`
  - libseccomp 2.6.1
  - SHA-256 `501f66c667225d53791b97e1d7cf85ab764c297d04881f60f38f451c4b0ee1be`

Na revisão ROCKNIX efetivamente fixada pelo script Fire4Nix (`3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb`), as receitas Bubblewrap e xdg-dbus-proxy nesses caminhos não foram encontradas; libseccomp é 2.6.0, SHA-256 `83b6085232d1588c379dc9b9cae47bb37407cf262e6e74993c61ba72d2a784dc`. Portanto, não copiar receitas do HEAD para um build baseado no SHA antigo sem uma decisão explícita de atualizar e fixar toda a árvore ROCKNIX.

#### Consequência para o desenho do build

- O kernel config não é o bloqueio primário: USER_NS, SECCOMP e SECCOMP_FILTER estão habilitados no arquivo RK3326 consultado.
- Ainda faltam a prova de política/runtime (sysctl e teste de user namespace no kernel real), a seleção de versões de Bubblewrap/proxy compatíveis com a árvore ROCKNIX fixada e a instalação dos helpers no rootfs final.
- A receita atual ROCKNIX 0.11.2 não satisfaz automaticamente a recomendação de segurança 0.12.0 discutida acima. Não promover 0.11.2 a perfil de navegação segura sem avaliação de CVEs/versão e sem confirmar a compatibilidade do kernel/runtime.
- A árvore atual oferece um ponto de partida de receita, mas a árvore antiga fixada pelo Fire4Nix não. A próxima mudança de código deve primeiro escolher entre (a) atualizar e congelar o source ROCKNIX para um commit com as receitas, ou (b) adicionar receitas equivalentes ao overlay Fire4Nix. Não manter uma mistura implícita de commits.
- A CMake cross-build do WPE ainda exige os caminhos absolutos de runtime para `bwrap` e `xdg-dbus-proxy`; o caminho final deve ser deliberado, instalado e verificado no pacote, não inferido do diretório do SDK.

Referências Git imutáveis:
- ROCKNIX HEAD: https://github.com/ROCKNIX/distribution/tree/0ecdf311d929cd4ec16941c97835e1a8ecf38583
- Kernel config RK3326 no HEAD: https://github.com/ROCKNIX/distribution/blob/0ecdf311d929cd4ec16941c97835e1a8ecf38583/projects/ROCKNIX/devices/RK3326/linux/linux.aarch64.conf
- Receita Bubblewrap: https://github.com/ROCKNIX/distribution/blob/0ecdf311d929cd4ec16941c97835e1a8ecf38583/packages/addons/addon-depends/flatpak-depends/bubblewrap/package.mk
- Receita xdg-dbus-proxy: https://github.com/ROCKNIX/distribution/blob/0ecdf311d929cd4ec16941c97835e1a8ecf38583/packages/addons/addon-depends/flatpak-depends/xdg-dbus-proxy/package.mk
- Receita libseccomp: https://github.com/ROCKNIX/distribution/blob/0ecdf311d929cd4ec16941c97835e1a8ecf38583/packages/security/libseccomp/package.mk

**Estado após esta passada:** kernel config RK3326 tem os recursos fundamentais compilados; a incerteza restante é política/runtime e alinhamento de versões/receitas. Nenhum build completo foi disparado e nenhum código de runtime foi alterado.


#### Inconsistência detectada: versão declarada do kernel no source fixado

Há uma divergência que precisa ser resolvida antes de usar a configuração RK3326 como prova da versão de kernel realmente construída:

- No commit ROCKNIX fixado pelo script WPE (`3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb`), `projects/ROCKNIX/devices/RK3326/linux/linux.aarch64.conf` traz cabeçalho gerado `Linux/arm64 7.1.2 Kernel Configuration`.
- No mesmo commit, `projects/ROCKNIX/packages/linux/package.mk` não tem um caso `RK3326`; o bloco `case` cai no padrão `PKG_VERSION=6.12.79`.
- No HEAD ROCKNIX consultado em 16/12 (`0ecdf311d929cd4ec16941c97835e1a8ecf38583`), `projects/ROCKNIX/packages/linux/package.mk` já tem caso explícito `RK3326|SDM845` com `PKG_VERSION=7.1.2`.

Assim, a configuração contendo `CONFIG_USER_NS=y` e `CONFIG_SECCOMP_FILTER=y` é evidência de que essas opções estão presentes no arquivo de configuração versionado, mas não prova que esse arquivo foi usado sem transformação para construir o kernel do source fixado nem que o R36H executa kernel 7.1.2. O pipeline de build pode aplicar `olddefconfig` e descartar símbolos incompatíveis com a versão real.

**Gate obrigatório:** não declarar Bubblewrap 0.12.0 compatível com o dispositivo apenas com base no cabeçalho do arquivo de configuração. Antes, verificar a versão de kernel efetivamente empacotada pelo source SHA escolhido e a configuração final gerada em `.config` após `olddefconfig`. Preferir atualizar o Fire4Nix para um único commit ROCKNIX coerente que contenha (a) a receita RK3326/kernel alinhada, (b) as receitas Bubblewrap/proxy e libseccomp, e (c) a configuração kernel final. Se isso não for viável, manter o overlay com versões e patches explicitamente fixados, sem misturar artefatos de árvores distintas.


### Auditoria complementar de kernel e versões do sandbox — 16/12/2026

Esta passada resolve parte da divergência anterior usando o conteúdo exato de `projects/ROCKNIX/packages/linux/package.mk`, não apenas o cabeçalho do arquivo de configuração.

#### Kernel efetivamente selecionado pela receita fixada

- No source ROCKNIX fixado `3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb`, o `case` de `projects/ROCKNIX/packages/linux/package.mk` não possui seleção específica RK3326 e cai no padrão `PKG_VERSION=6.12.79`.
- No HEAD ROCKNIX auditado `0ecdf311d929cd4ec16941c97835e1a8ecf38583`, há caso explícito `RK3326|SDM845` selecionando Linux 7.1.2.
- Portanto, para a receita fixada, a versão declarada pela receita é **6.12.79**. O cabeçalho do config RK3326 nessa mesma revisão também declara 6.12.79. Isso remove a divergência textual anterior entre cabeçalho 7.1.2 e receita 6.12.79; ainda falta capturar o `.config` final do build após `olddefconfig` para comprovar as opções efetivamente aplicadas.
- O config versionado contém `CONFIG_USER_NS=y`, `CONFIG_NAMESPACES=y`, `CONFIG_SECCOMP=y` e `CONFIG_SECCOMP_FILTER=y`. Isso continua sem provar que user namespaces não privilegiados são permitidos pela política do sistema em execução.

#### Seleção segura do Bubblewrap

- A receita do HEAD ROCKNIX auditado ainda usa Bubblewrap 0.11.2 (SHA-256 `3fc7b94dd133539365dc573fe79d207802ce433e6e34b791a8b1080b17803a28`). Não reutilizar essa versão como runtime seguro: upstream marca versões anteriores a 0.12.0 como afetadas por GHSA-pxhw-h44j-8pfx / CVE-2026-87766.
- O release upstream verificável mais recente nesta auditoria é **0.13.1**, tarball SHA-256 `0e85c8702248b8dd64144f594147553650cdd0e4c951690345faace79c217c4d`. O release 0.12.0 corrigiu a falha de symlink via `openat2(RESOLVE_IN_ROOT)` e removeu suporte a binário setuid; 0.13.0 adicionou uso de `mount_setattr()` em kernels 5.12+ quando compilado com `assume_kernel` adequado; 0.13.1 inclui correção adicional de abertura de diretórios sem permissão de leitura.
- Para o kernel declarado 6.12.79, o candidato coerente de build é Bubblewrap 0.13.1 com `assume_kernel=6.12.79`, desde que o build use headers Linux 6.12.79 correspondentes e o kernel final contenha os syscalls necessários. Não selecionar 0.13.2 sem release/tag, tarball e hash verificáveis.
- O build precisa ser sem setuid e depender de user namespaces. A configuração `CONFIG_USER_NS=y` é necessária, mas o gate final também precisa testar a criação de user namespace por processo não privilegiado no rootfs/kernel alvo; esse teste físico permanece adiado.

#### Receitas e alinhamento de dependências

- No HEAD ROCKNIX `0ecdf311d929cd4ec16941c97835e1a8ecf38583`, as receitas localizadas são Bubblewrap 0.11.2 e xdg-dbus-proxy 0.1.7 (SHA-256 `232d2eb9b456fa1e307322da1bfeb4849eb410750a2a16a5de51ed2c2eb919e6`), além de libseccomp 2.6.1.
- Na revisão fixada pelo Fire4Nix, libseccomp é 2.6.0 (SHA-256 `83b6085232d1588c379dc9b9cae47bb37407cf262e6e74993c61ba72d2a784dc`), e não foram encontradas receitas de Bubblewrap ou xdg-dbus-proxy nos caminhos usados pelo HEAD.
- Não misturar o kernel 6.12.79 da revisão fixada com receitas/SDK do HEAD sem atualizar o SHA de toda a árvore. A implementação mais controlável é adicionar receitas equivalentes ao overlay Fire4Nix, fixando versões, hashes e dependências target/host explicitamente, ou então atualizar toda a árvore ROCKNIX como uma única decisão rastreável.

#### Próximo gate antes de editar o pipeline de WPE

1. Obter a versão e o hash exatos dos headers usados na compilação do kernel 6.12.79 e do WPE; confirmar no log/cache do build que o `.config` final mantém USER_NS, namespaces e seccomp.
2. Criar um teste de build/CI para Bubblewrap 0.13.1 sem setuid, com `assume_kernel=6.12.79`, usando headers correspondentes; validar ELF AArch64, dependências e chamadas `openat2`/`mount_setattr`.
3. Fixar xdg-dbus-proxy e libseccomp da mesma origem/SDK ROCKNIX, sem bibliotecas do host. A receita ROCKNIX 0.1.7 é um ponto de partida, não prova de runtime integrado.
4. Definir um caminho absoluto e estável para `bwrap` e `xdg-dbus-proxy` no pacote Fire4Nix. O caminho compilado no WPE deve existir na instalação real; não apontar para o host ou para o caminho temporário do SDK.
5. Só depois alterar o script WPE para sandbox ON e criar gate que recuse publicação se o CMakeCache indicar OFF, se os helpers não forem AArch64, ou se hashes/proveniência estiverem ausentes.

Referências:
- ROCKNIX kernel package na revisão fixada: https://github.com/ROCKNIX/distribution/blob/3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb/projects/ROCKNIX/packages/linux/package.mk
- ROCKNIX kernel package no HEAD auditado: https://github.com/ROCKNIX/distribution/blob/0ecdf311d929cd4ec16941c97835e1a8ecf38583/projects/ROCKNIX/packages/linux/package.mk
- Bubblewrap releases: https://github.com/containers/bubblewrap/releases
- Bubblewrap NEWS: https://github.com/containers/bubblewrap/blob/main/NEWS.md
- GHSA-pxhw-h44j-8pfx: https://github.com/containers/bubblewrap/security/advisories/GHSA-pxhw-h44j-8pfx

**Estado após esta passada:** versão da receita de kernel fixada identificada como 6.12.79; Bubblewrap 0.13.1 é o candidato de segurança, não ainda um runtime validado. Nenhuma build completa foi iniciada, nenhum artefato foi publicado e nenhum teste no R36H foi presumido.


### Implementação inicial do probe Bubblewrap AArch64 — 16/12/2026

#### Correção da consulta upstream
- O `NEWS.md` upstream já contém um cabeçalho `bubblewrap 0.13.2`, mas o campo de release está literalmente `Released: ...`; não há data, notas nem hash de tarball publicados nessa entrada. O histórico de Releases e o índice de pacotes consultados continuam identificando **v0.13.1 (2026-10-14)** como a versão efetivamente publicada. Portanto, 0.13.2 não foi selecionada nem considerada release confirmada.
- Bubblewrap 0.13.1 permanece fixado pelo tarball SHA-256 `0e85c8702248b8dd64144f594147553650cdd0e4c951690345faace79c217c4d`.
- Correção de dependências: a receita Meson upstream de Bubblewrap requer **libcap**; SELinux é opcional. libseccomp é opcional para testes, não uma dependência obrigatória do executável Bubblewrap. xdg-dbus-proxy é um helper independente e não deve ser descrito como dependência direta de Bubblewrap.

#### Arquivos criados na branch de continuidade
- `scripts/build-bubblewrap-rocknix-aarch64.sh`: probe de cross-build com o toolchain ROCKNIX fixado; baixa libcap 2.76 e Bubblewrap 0.13.1 com SHA-256 fixos; compila libcap estático; configura Meson para AArch64; desabilita SELinux, testes e setuid; fixa `assume_kernel=6.12.79`; exige headers que exponham `__NR_openat2` e `__NR_mount_setattr`; valida ELF AArch64, ausência de RPATH/RUNPATH e ausência de setuid; grava proveniência e checksums.
- `.github/workflows/r36h-bubblewrap-rocknix-aarch64.yml`: workflow limitado a esse probe, restaurando os artefatos de toolchain e stage-1 já fixados, sem compilar WPE novamente e sem tocar no firmware.

#### Limites deliberados do probe
- O script altera apenas o diretório stage recebido e o diretório de saída do job. Não instala nada em `/usr` do runner nem no dispositivo.
- O artefato, se o workflow passar, será apenas um binário AArch64 estático/ELF-validado e relatório de build. Não comprova criação de user namespaces sem privilégio, política de kernel em runtime, montagem real, funcionamento no R36H ou integração WPE.
- `ENABLE_BUBBLEWRAP_SANDBOX=OFF` permanece inalterado no build WPE existente. Não ativar sandbox no WPE antes de validar o helper, o rootfs e o comando efetivo que o WPE executa.
- O workflow foi criado e o primeiro run foi iniciado automaticamente pelo push. A conclusão e a disponibilidade dos artefatos de toolchain precisam ser verificadas no run; não registrar PASS antes de seu término.

#### Próximos gates
1. Confirmar conclusão do workflow `Fire4Nix ROCKNIX AArch64 Bubblewrap build probe` e corrigir falhas reais do cross-build, se houver.
2. Testar a execução de bwrap num ambiente ROCKNIX equivalente com user namespaces não privilegiados; a compilação por si só não é esse teste.
3. Definir o perfil de sandbox WPE e decidir separadamente se xdg-dbus-proxy é necessário ao modelo de D-Bus usado pelo launcher.
4. Só então integrar o binário ao runtime e alterar a opção CMake, preservando o gate que bloqueia pacotes com sandbox OFF.

Referências upstream:
- Release Bubblewrap 0.13.1 e hash: https://github.com/containers/bubblewrap/releases/tag/v0.13.1
- NEWS upstream (0.13.2 ainda sem data de release): https://github.com/containers/bubblewrap/blob/main/NEWS.md
- Meson build e dependências 0.13.1: https://github.com/containers/bubblewrap/blob/v0.13.1/meson.build
- libcap 2.76 na árvore ROCKNIX fixada: https://github.com/ROCKNIX/distribution/blob/3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb/packages/devel/libcap/package.mk

**Estado após esta passada:** probe de compilação criado e submetido à CI; build ainda em andamento no momento do registro. Nenhum binário foi declarado pronto, nenhuma integração WPE foi ativada e nenhum teste físico foi alegado.


#### Resultado da primeira execução da CI do probe — 16/12/2026
- Workflow run #1 `49732847343` e run #2 `49732933308` falharam antes de compilar Bubblewrap.
- A falha ocorreu no passo **Restore pinned ROCKNIX AArch64 host toolchain** ao tentar recuperar o artefato `ROCKNIX-RK3326-toolchain-HOST-ONLY` do run `39525819979`. A API de artefatos confirma que esse run não possui mais artefatos disponíveis; o artefato está expirado/removido. O stage-1 `Fire4Nix-STEP1-Unified-RK3326-AARCH64-SDK-NOT-INSTALLABLE` do run `39712898635` também não tem mais artefatos disponíveis.
- O log do Actions mostra `Unable to download artifact(s): Bad credentials`; a consulta da lista de artefatos dos dois runs retorna lista vazia. A falha é de insumo de CI ausente, não de compilação do código Bubblewrap.
- A chave do binário pkg-config no cross-file Meson foi corrigida de `pkgconfig` para `pkg-config` no commit `ce6477e76e7d3d3773406d7a579c4ca6b05e22a3`. Essa correção ainda não foi exercitada porque o job não passou da restauração do toolchain.
- Não repetir builds de Bubblewrap até regenerar ou fornecer artefatos válidos do toolchain e do stage-1. Não declarar o probe como aprovado.
- O bootstrap que produziu o toolchain é o workflow histórico `.github/workflows/rocknix-rk3326-toolchain.yml` da branch `fix/rocknix-xmlstarlet-source-verified-20261020`; ele executa `scripts/build-rocknix-rk3326-toolchain.sh` e tem timeout de 180 min. Esse workflow e script não estão presentes na branch atual. Reexecutar o bootstrap exige restaurar essa cadeia de forma explícita; stage-1 ainda depende de 15 artefatos de dependências que também precisam ser regenerados, portanto não assumir que basta refazer somente o toolchain.

**Estado CI atualizado:** instalação de ferramentas host passou; download do toolchain falhou por artefato indisponível; nenhuma compilação de libcap/Bubblewrap começou; nenhum artefato AArch64 foi gerado.

### Auditoria de disponibilidade dos insumos — 16/12/2026 (verificação final da retomada)

Verificação direta da API de artefatos do GitHub Actions, após as falhas do probe Bubblewrap:

- O workflow de auditoria de fontes no commit `9f8d948fdd4ede46e11d371882e6cf8098480423`, run [49733094671](https://github.com/Baltdh/Fire4nix/actions/runs/49733094671), concluiu com **success**. Seus gates de sintaxe, integridade de arquivos históricos, regressões Python/compiladas, JavaScript offline e fixtures do launcher passaram. Isso não é build ARM64 nem validação de hardware.
- O probe Bubblewrap run [49732933308](https://github.com/Baltdh/Fire4nix/actions/runs/49732933308) falhou na etapa de restauração do toolchain, antes de qualquer compilação. O log mostra `Unable to download artifact(s): Bad credentials`; a consulta direta à API para o run de toolchain `39525819979` e para o SDK unificado `39712898635` retornou arrays de artefatos vazios. Portanto, o insumo não está disponível nesse run. A mensagem do action é genérica e não deve ser tratada como diagnóstico suficiente de credenciais.
- A auditoria consultou individualmente os 17 runs que compõem o toolchain e os 15 estágios de dependências registrados na seção da Etapa 1. Todos retornaram **nenhum artefato**. O artefato de SDK/stage1 consolidado do run `39705580079` também não existe mais.
- Ainda existem artefatos antigos de outubro, inclusive `Fire4Nix-ROCKNIX-ARM64-WPE-Core-INCOMPLETE-EXPERIMENTAL`, `Fire4Nix-WPE-ARM64-launcher-experimental` e pacotes de diagnóstico. Eles não são o toolchain HOST-ONLY nem o stage1 unificado exigidos pelo probe Bubblewrap. Não os renomear nem os tratar como substitutos sem validar conteúdo, origem, commit ROCKNIX, arquitetura e closure.
- A listagem de workflows recentes confirma que a auditoria passou no HEAD atual e que as duas tentativas do probe falharam no mesmo ponto. Não houve build de libcap/Bubblewrap, não foi produzido ELF ARM64 novo e o sandbox do WPE continua OFF.

**Decisão operacional:** não repetir o probe nem iniciar uma reconstrução completa do SDK. Próxima tarefa é recuperar/reconstruir primeiro o toolchain HOST-ONLY e o stage1 a partir de fontes imutavelmente fixadas, com retenção suficiente e manifestos SHA-256; só então retomar o build Bubblewrap. O artefato WPE incompleto de outubro pode servir apenas como evidência histórica/diagnóstica, não como runtime de produção. Manter o sandbox OFF até que Bubblewrap, xdg-dbus-proxy, libseccomp, paths absolutos do runtime e teste real de user namespaces estejam integrados e aprovados.

### Recuperação mínima do toolchain — método upstream confirmado (16/12/2026)

A inspeção da árvore ROCKNIX no mesmo commit fixado pelo Fire4Nix (3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb) encontrou um método upstream mais específico do que reconstruir a imagem completa:

- packages/virtual/toolchain/package.mk define o pacote virtual toolchain; suas dependências de host incluem ferramentas de build e suas dependências target incluem toolchain:host, gcc:host, patchelf:host e pax-utils:host.
- O workflow upstream .github/workflows/build-aarch64-toolchain.yml usa o comando exato ./scripts/build_mt toolchain alsa-lib llvm:host dentro da imagem Docker oficial ROCKNIX e arquiva build.ROCKNIX-${DEVICE}.aarch64/toolchain, build, install_* e .stamps em aarch64-toolchain (${DEVICE}).
- Isso permite planejar uma recuperação direcionada do toolchain RK3326, em vez de disparar make docker-RK3326 e compilar a distribuição inteira. O workflow upstream usa ccache quando disponível, tentativas limitadas e produz um artefato explícito de toolchain.
- Referências imutáveis: https://github.com/ROCKNIX/distribution/blob/3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb/.github/workflows/build-aarch64-toolchain.yml ; https://github.com/ROCKNIX/distribution/blob/3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb/packages/virtual/toolchain/package.mk ; https://github.com/ROCKNIX/distribution/blob/3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb/scripts/build.
- O guia geral ROCKNIX estima cerca de 10 horas e 200 GB livres para um primeiro build de dispositivo completo. Isso reforça que o alvo correto é o workflow restrito de toolchain, não um make RK3326 integral. A estimativa geral não deve ser aplicada como duração exata do alvo restrito.

**Próxima implementação recomendada:** criar um workflow Fire4Nix de recuperação apenas do toolchain, copiando o contrato upstream e fixando o mesmo SHA ROCKNIX; publicar o artefato com nome, digest, manifesto e retenção suficiente. Em seguida, recuperar os 15 estágios de dependências por suas receitas/commits fixados e consolidá-los com o assembler já existente. Só após validar ambos os insumos executar o probe Bubblewrap. Esta retomada ainda não disparou nenhum build pesado.

### Workflow de recuperação do toolchain RK3326 — implementação (16/12/2026)

Foi criado `.github/workflows/r36h-rocknix-aarch64-toolchain-recovery.yml` para recuperar apenas o toolchain host AArch64, sob `workflow_dispatch` (não dispara build pesado automaticamente em push).

Contrato implementado:
- Checkout Fire4Nix e ROCKNIX em commits separados; ROCKNIX fixado em `3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb`.
- Ambiente `PROJECT=ROCKNIX`, `DEVICE=RK3326`, `ARCH=aarch64`.
- Usa a imagem oficial `ghcr.io/rocknix/rocknix-build:latest` e o comando upstream `./scripts/build_mt toolchain alsa-lib llvm:host`.
- Exige o cross-compiler `aarch64-rocknix-linux-gnu-gcc` e confirma o triple antes de empacotar.
- Empacota `toolchain`, diretório de build, stamps e diretórios `install_*` disponíveis em `.tar.zst`; produz `PROVENANCE.txt` e `SHA256SUMS.txt` e publica artifact por 30 dias.
- Timeout de 240 minutos, concorrência serializada e logs preservados no artifact.

Foi ajustado `.github/workflows/r36h-bubblewrap-rocknix-aarch64.yml`: agora é somente manual e recebe os run IDs do toolchain recém-gerado e do SDK stage1 regenerado; verifica o SHA-256 e o commit de origem do toolchain antes de extrair. O download não aponta mais para os run IDs expirados.

**Limites ainda existentes:** o workflow de recuperação foi criado, mas ainda não foi executado. Portanto não existe toolchain novo validado. Os 15 artefatos stage1 antigos também expiraram e precisam ser reconstruídos antes do probe Bubblewrap. Nenhum ELF Bubblewrap foi produzido; WPE sandbox continua OFF. Não iniciar integração ou alterar essa configuração com base apenas na criação dos workflows.

**Execução manual:** abrir Actions → `Fire4Nix ROCKNIX RK3326 AArch64 host toolchain recovery` → Run workflow. Após sucesso, anotar o run ID e o artifact `Fire4Nix-ROCKNIX-RK3326-AARCH64-TOOLCHAIN`. Não iniciar o workflow Bubblewrap até que o novo stage1 esteja disponível.

### Correções de CI durante revisão dos workflows (16/12/2026)

- Revisão do workflow Bubblewrap encontrou expressões GitHub escapadas como `\\${{ ... }}` nos campos repository/token/path. Corrigidas para `${{ ... }}`; sem isso o download cross-run não receberia os valores resolvidos pelo Actions.
- O workflow Bubblewrap agora instala `zstd`, valida o SHA-256 e a proveniência e extrai o archive no diretório `rocknix-source`, preservando a árvore `build.ROCKNIX-RK3326.aarch64` esperada pelo script.
- Uma execução da auditoria (run 49733704274) falhou antes dos testes porque o runner `ubuntu-latest` foi resolvido como Ubuntu 26.04 e o repositório Microsoft retornou HTTP 403 durante `apt-get update`. O runner da auditoria foi fixado em `ubuntu-24.04` para remover a dependência da imagem latest instável. Isso é uma falha de ambiente de CI, não regressão confirmada do código.
- A recuperação do toolchain permanece exclusivamente manual. Não houve build pesado disparado nesta revisão.

### Correção do mapa de dependências Stage 1 — pré-requisitos anteriores aos 15 grupos

A auditoria recursiva do workflow histórico `r36h-rocknix-eight-deps-jpeg.yml` revelou que os 15 artifacts consolidados não representam a cadeia completa:

- O grupo JPEG/eight (run `39683307528`) depende do estágio `SEVEN-REAL-DEPS` do run `39682062894`.
- O estágio de sete dependências depende do `SIX-REAL-DEPS` do run `39679782372` e do GLib 2.85.1 do run `39680591647`.
- O estágio de seis dependências depende ainda de LibPNG (`39677982091`), SQLite (`39539424500`), libtasn1 (`39538774186`), libffi (`39678224570`) e PCRE2 (`39679260246`), além do toolchain.
- Os arquivos de workflow originais para vários desses estágios não existem na branch atual; foi possível recuperar seu conteúdo somente consultando os commits históricos associados aos runs.

Assim, a reconstrução completa do Stage 1 exige recuperar também essa cadeia de pré-requisitos, não apenas repetir os 15 grupos finais. A contagem mínima confirmada neste mapa é 23 artifacts/etapas de dependência mais o toolchain, incluindo os estágios de integração. Não disparar os 15 grupos isoladamente: faltariam os inputs SIX/SEVEN e seus cinco componentes-base. O novo workflow de toolchain resolve somente o insumo do compilador; ainda não resolve os estágios target.

### Correção de escopo do probe Bubblewrap — 16/12/2026

A inspeção linha a linha de `scripts/build-bubblewrap-rocknix-aarch64.sh` mostrou que o probe independente do Bubblewrap **não consome o SDK Stage 1 completo**. O script exige apenas:

- toolchain AArch64 e sysroot válido (headers e libc);
- diretório de staging com `usr/`;
- libcap 2.76 estática, que o próprio script compila e instala no staging antes de executar Meson/pkg-config.

Não há leitura de `stage1-reports`, dos 15 grupos de pacotes, nem das saídas SIX/SEVEN/GLib no script. Esses artefatos continuam relevantes para reconstruir o runtime WPE completo, mas não são pré-requisito técnico para produzir e auditar o ELF isolado do Bubblewrap.

**Mudança aplicada no workflow consumidor** `.github/workflows/r36h-bubblewrap-rocknix-aarch64.yml`:
- removido o input `stage1_run_id` e o download do artefato Stage 1;
- removidas as verificações de relatórios Stage 1 que não eram consumidos pelo script;
- criado staging mínimo vazio; o próprio script gera e instala libcap nesse staging;
- mantida a validação de SHA-256, proveniência, commit ROCKNIX, triple AArch64 e arquitetura ELF do sysroot;
- agora o probe depende somente do run de recuperação do toolchain.

Também alinhei o ambiente do workflow de recuperação com o workflow oficial ROCKNIX, adicionando `AUTOREMOVE=yes` e `AUTOREMOVE_BLOCK="gcc glibc libtool flex"`. A sequência `./scripts/build_mt toolchain alsa-lib llvm:host` foi conferida diretamente no workflow oficial `.github/workflows/build-aarch64-toolchain.yml` do ROCKNIX e no script `scripts/build_mt` do commit fixado.

**Estado da execução:** na consulta ao GitHub em 16/12/2026, não havia nenhum run `workflow_dispatch` do Fire4Nix. Portanto, a recuperação do toolchain ainda não começou e não há artefato de toolchain validado. O próximo gate é executar manualmente o workflow de recuperação; depois, usar somente seu run ID no probe Bubblewrap.

**Limite mantido:** o resultado do probe será apenas um ELF AArch64 isolado com checks de build/proveniência. Não prova user namespaces em runtime, integração WPE, nem funcionamento físico no R36H. `ENABLE_BUBBLEWRAP_SANDBOX` permanece OFF até a integração completa e os gates correspondentes.


### Nota operacional sobre workflow_dispatch — 16/12/2026

A branch padrão do repositório é main. Os dois workflows de recuperação/probe existem atualmente apenas na branch codex/fire4nix-continuation-20261214. A documentação oficial GitHub Actions confirma que workflow_dispatch só recebe eventos quando o arquivo está presente na branch padrão. Assim, **não orientar o usuário a clicar em Run workflow ainda**: primeiro os arquivos precisam ser integrados a main (ou disponibilizados ali por uma PR aprovada). Depois disso, a execução pode selecionar a branch de continuidade como ref. Essa condição explica por que não há runs de dispatch e evita instruções de execução que não funcionariam.


### Integração mínima para habilitar workflow_dispatch na main — 16/12/2026

A branch de continuidade está 259 commits à frente de main e contém uma cadeia ampla de alterações não relacionadas diretamente ao disparo dos workflows. Não retargetar o PR #192 para main nem integrar a cadeia inteira apenas para disponibilizar o workflow manual.

Foi criada uma branch limpa a partir de main: `codex/fire4nix-toolchain-dispatch-main-20261216`, e aberta a PR draft #193: https://github.com/Baltdh/Fire4nix/pull/193. Ela contém exatamente três arquivos:
- `.github/workflows/r36h-rocknix-aarch64-toolchain-recovery.yml`
- `.github/workflows/r36h-bubblewrap-rocknix-aarch64.yml`
- `scripts/build-bubblewrap-rocknix-aarch64.sh`

A PR #193 está aberta, draft, mergeable=true na última consulta; 3 commits/3 arquivos, 333 adições, 0 remoções. A auditoria foi disparada nos commits da nova branch e estava em andamento; run `49734541470` já havia passado setup, instalação de dependências e verificação de sintaxe/integridade, enquanto regressões host ainda executavam. Run mais recente `49734570944` estava iniciando checkout.

A integração não dispara build de toolchain por push: ambos os novos workflows usam somente `workflow_dispatch`. Após aprovação/merge da PR #193 na main, o workflow de recuperação estará habilitado no Actions. A PR #192 permanece separada, aberta e draft, para a cadeia maior do runtime.


### Resultado da auditoria da PR mínima #193 — 16/12/2026

A auditoria herdada da main falhou na etapa `Run all host Python and compiled tab/build regressions`, não em sintaxe dos três arquivos adicionados. Logs dos runs `49734541470` e `49734549705` mostram duas falhas em `native/tests/test_isolated_egl_package.py`:
1. `test_runner_and_probe_are_both_required_and_packaged_at_root`: espera `Executar-Teste-Isolado.sh` no destino do empacotador, mas o `source_files()` atual não o inclui.
2. `test_missing_probe_blocks_package`: o fixture omite `Habilitar-Teste-Ports.sh`, então a função levanta `MISSING_TESTKIT_INSTALLER:Habilitar-Teste-Ports.sh` antes da exceção esperada para `Fire4Nix-EGL-R36H.py`.

Verificado na própria main: o teste já existe e `installer/Executar-Teste-Isolado.sh` não existe. A PR #193 compara somente três arquivos novos (os dois workflows `workflow_dispatch` e o script Bubblewrap); portanto, essas falhas são inconsistência preexistente da base e estão fora do escopo desta integração. Não alterar silenciosamente o empacotador/testes nesta PR de CI; registrar como trabalho separado para corrigir baseline. A PR #193 permanece draft, aberta e mergeable=true, mas não deve ser promovida a ready/merged com o check vermelho sem decisão explícita sobre essa falha preexistente.


### Atualização da PR mínima #193 após corrigir baseline — 16/12/2026

A primeira rodada de auditoria da PR #193 confirmou duas falhas reais do baseline `main` no teste `test_isolated_egl_package.py`. Para não deixar o PR com check vermelho por regressão já codificada no teste, a branch limpa foi ampliada com a correção mínima extraída da branch de continuidade:
- adiciona `installer/Executar-Teste-Isolado.sh` (runner com verificação de `PACOTE-SHA256SUMS.txt` antes de executar componentes nativos);
- atualiza `scripts/package-first-r36h-ports-candidate.py` para incluir o runner e o probe EGL como par no ZIP;
- atualiza `native/tests/test_isolated_egl_package.py` para fornecer o testkit installer no fixture válido e manter o caso de componente ausente testando a falha correta.

A PR #193 agora tem seis arquivos, seis commits, e continua baseada em main, draft e mergeable=true. A segunda rodada de auditorias foi disparada nos commits `4fecf44`, `253a85a` e `e801fc`; no último monitoramento ainda estavam in_progress. Links: runs `49734764199`, `49734770362`, `49734780675` e `49734780634`. Não marcar ready nem integrar até confirmar a auditoria do HEAD `e801fcadec87c7b1e9198aa5dff2cbb261d18b09` como success.


### Fechamento da rodada de auditoria da PR #193 — 16/12/2026

O HEAD `e801fcadec87c7b1e9198aa5dff2cbb261d18b09` passou a auditoria ampla: run `49734780675` = success. O workflow FourCC/WebKit/process artifacts também passou: run `49734780482` = success.

Um workflow diferente, `r36h-first-offline-ports-candidate.yml`, falhou no run `49734780634` ao tentar baixar o artifact `Fire4Nix-0.86-R36H-ARM64-Native-Test` do run `39880058319`, que expirou. Falha ocorre na etapa de download; o job de montagem do ZIP foi skipped, sem executar testes de pacote. É dívida operacional do workflow consumidor/artifact histórico, não falha do build Bubblewrap nem da auditoria host. Regerar o artifact nativo é trabalho separado; não declarar o primeiro pacote R36H validado.

Estado da PR #193: aberta, draft, mergeable=true; seis arquivos; auditoria principal verde. Ainda requer revisão humana antes de sair de draft/merge. Depois do merge, os workflows `workflow_dispatch` ficam disponíveis na main e a recuperação de toolchain pode ser iniciada manualmente. Até lá não existe toolchain nem ELF Bubblewrap novo.


### Recuperação do artifact nativo e correção do workflow consumidor — 16/12/2026

A falha do run `49734780634` foi rastreada até uma referência fixa ao run expirado `39880058319` no workflow `.github/workflows/r36h-first-offline-ports-candidate.yml`. A referência aparecia tanto no job de testes do empacotador quanto no job de montagem do ZIP real.

O artifact não precisou ser reconstruído do zero: o workflow produtor `.github/workflows/fire4nix-native-086.yml` foi executado novamente no contexto da PR #193. Run `49734770255` concluiu **success** e publicou novamente `Fire4Nix-0.86-R36H-ARM64-Native-Test` (artifact ID `16970020389`, não expirado, criado em 16/12/2026). As sete etapas do job AArch64, incluindo compilação, selftest, lifecycle mock e empacotamento, passaram. O consumidor mantém a verificação SHA-256 esperada `4295f354873519802fc5817a1ee6d194489d1cc824fcd8e2cb65569d0fa0f1f4` e a validação ELF AArch64 antes dos testes.

Correção aplicada na branch `codex/fire4nix-toolchain-dispatch-main-20261216`, PR #193:
- remove os dois `run-id: 39880058319` fixos;
- adiciona resolução dinâmica via GitHub API do último run bem-sucedido do workflow produtor (workflow ID `385051060`) que contenha o artifact nomeado e ainda não expirado;
- no job pull_request, restringe a busca ao branch da PR e exige que o run esteja associado à mesma PR;
- no job de montagem disparado por workflow_run/dispatch, busca um run bem-sucedido no mesmo repositório;
- preserva a validação SHA-256 e ELF após o download, para não confiar apenas no nome do artifact.

Commits desta correção: `92ff3eb3e61855b495da6ebaea1f789fa57fdcaf` e `b2c917cdb85a78ebb3febc29f617dcc2d8bbbf8f`. A atualização foi incluída na PR #193 como sétimo arquivo. A execução de validação do consumidor no HEAD `92ff3eb` iniciou no run `49736066139`; depois houve um ajuste pequeno no filtro de associação da PR para aceitar artifact produzido por commit anterior da mesma PR. A nova execução no HEAD `b2c917c` ainda precisa terminar. Não declarar a correção validada até confirmar o job `packager-tests` e a auditoria geral como success.

O artifact nativo é um launcher/test harness, não o runtime WPE/WebKit e não prova funcionamento físico no R36H. O pacote completo continua não validado em hardware. A PR #193 permanece draft; não fazer merge sem autorização.


### Fechamento do bloqueio do artifact e recuperação do probe EGL — 16/12/2026

No run `49736097499`, a resolução dinâmica selecionou corretamente o run produtor `49734770255`, baixou o artifact, validou SHA-256 e arquitetura ELF. Os testes de empacotador seguintes falharam apenas porque o probe `installer/Fire4Nix-EGL-R36H.py` estava ausente da branch mínima (existe na branch de continuidade, não na main). O probe foi copiado byte a byte da branch `codex/fire4nix-continuation-20261214` para a branch da PR #193. Ele é um diagnóstico read-only de EGL/GLES, cria contexto/pbuffer offscreen e não modifica firmware/serviços; sucesso EGL não equivale a WPE desenhando numa surface Wayland.

O workflow `r36h-first-offline-ports-candidate.yml` também não incluía os caminhos do runner/probe/teste nos filtros `paths`; foram adicionados `installer/Executar-Teste-Isolado.sh`, `installer/Fire4Nix-EGL-R36H.py` e `native/tests/test_isolated_egl_package.py` em push e pull_request para que futuras alterações executem o gate correto.

No HEAD `598a80d3cf62cd6a15e4f9e62591c9514a3d9013`, o job `packager-tests` passou em run `49736223730`; os testes FourCC/WebKit/process artifacts passaram em `49736223736`. Auditoria ampla `49736223748` e guard ABI `49736215495` estavam em andamento no momento da atualização. O ZIP candidato completo continua sem ser montado porque ainda falta runtime WPE real autenticado; não afirmar teste físico R36H nem funcionamento gráfico.


### Auditoria final da PR mínima #193 após recuperação dos inputs — 16/12/2026

HEAD atual: `598a80d3cf62cd6a15e4f9e62591c9514a3d9013`.

Todos os gates de CI aplicáveis à branch da PR terminaram em **success**:
- Auditoria geral da PR, incluindo sintaxe, regressões Python/compiladas, JavaScript offline e fixtures do launcher/diagnóstico: run `49736249353` = success.
- Workflow do primeiro candidato Ports: run `49736249344` = success. `packager-tests` passou após baixar o artifact nativo válido, confirmar hash SHA-256 e arquitetura AArch64, e executar os testes do empacotador. O job `assemble-real-test-candidate` foi **skipped** por desenho: ainda não há run WPE real autenticado fornecido.
- Auditoria FourCC/WebKit/process artifacts: run `49736249296` = success.
- Guard ABI R36H ELF/GLIBC/GStreamer: run `49736215495` = success no commit `16f139d`, que contém o probe EGL recém-adicionado; o commit seguinte `598a80d` só ampliou filtros de paths do workflow consumidor.

A resolução dinâmica do artifact nativo substituiu a referência expirada `39880058319`. A origem atual é o run `49734770255`; o download e o hash/ELF foram efetivamente verificados pelo workflow consumidor. O probe `installer/Fire4Nix-EGL-R36H.py` veio da branch de continuidade e foi incluído na PR; os filtros paths agora cobrem probe, runner e teste.

Estado da PR #193 na última consulta: aberta, draft, base `main`, mergeable=true, HEAD `598a80d3cf62cd6a15e4f9e62591c9514a3d9013`, oito arquivos. Não foi marcada ready nem merged. Nenhum workflow manual de recuperação do toolchain foi disparado, pois os workflows `workflow_dispatch` só estarão disponíveis após a integração à branch padrão e não houve autorização para merge.

**Próximo gate operacional após revisão/merge humano:** executar manualmente o workflow de recuperação do toolchain ROCKNIX RK3326 AArch64; verificar o artifact e sua proveniência/checksum; só então executar o probe Bubblewrap. O runtime WPE Stage 1 segue separado e ainda exige a cadeia de dependências identificada nas notas. Não habilitar sandbox nem afirmar funcionamento gráfico/hardware.

### Integração dos workflows à main — 16/12/2026

A autorização do mantenedor foi recebida e a PR mínima #193 foi marcada ready e integrada por squash:
- PR: https://github.com/Baltdh/Fire4nix/pull/193
- Merge commit: `f0e3406b1573f62b7378db8da69d9dc1d7a65e70`
- `main` foi confirmado no mesmo SHA após o merge.
- PR #193: closed/merged.
- PR #192: permanece aberta, draft, base `codex/r36h-runtime-loader-provenance-20261031`; não foi alterada nem integrada.

Verificação pós-merge:
- Workflow `Fire4Nix ROCKNIX RK3326 AArch64 host toolchain recovery`: presente na main, estado GitHub Actions `active`, workflow ID `456134563`, trigger `workflow_dispatch`.
- Workflow `Fire4Nix ROCKNIX AArch64 Bubblewrap build probe`: presente na main, estado `active`, workflow ID `456111977`, trigger `workflow_dispatch`.
- Os workflows estão disponíveis para execução manual na branch padrão. O conector GitHub disponível nesta sessão permite leitura de workflows/runs e operações de PR, mas não expõe uma ação de dispatch; portanto nenhum run de recuperação foi iniciado por esta sessão.
- Link direto para abrir a tela de execução manual: https://github.com/Baltdh/Fire4nix/actions/workflows/r36h-rocknix-aarch64-toolchain-recovery.yml

Próximo gate: iniciar o workflow de recuperação do toolchain na main; aguardar até success; validar artifact, manifesto SHA-256 e proveniência. Só então iniciar o workflow Bubblewrap informando o run ID do toolchain. Não iniciar Stage 1, não ativar `ENABLE_BUBBLEWRAP_SANDBOX` e não declarar funcionamento em hardware sem os respectivos testes.

## Atualização de continuidade — 16/12/2026 após integração da PR #193

### Integração na branch padrão
- PR #193 foi integrada por squash.
- Commit de integração: `f0e3406b1573f62b7378db8da69d9dc1d7a65e70`.
- `main` foi consultada diretamente e aponta para esse commit.
- O workflow `.github/workflows/r36h-rocknix-aarch64-toolchain-recovery.yml` está ativo na branch padrão (workflow ID `456134563`).
- O workflow Bubblewrap também está presente em `main` e exige o input `toolchain_run_id`.

### Estado pós-merge verificado
- Os workflows acionados pelo push do merge em `main` concluíram com sucesso: auditoria ampla, guard ABI e workflow de candidato WPE/Ports. Isso representa CI de validação, não compilação do toolchain.
- Consulta dos runs do workflow de recuperação não encontrou execução. Portanto, ainda não existe run ID de toolchain nem artifact `Fire4Nix-ROCKNIX-RK3326-AARCH64-TOOLCHAIN` gerado após a integração.
- O script Bubblewrap foi revisado estaticamente. Ele valida o triple AArch64, fixa hashes de libcap 2.76 e Bubblewrap 0.13.1, exige os headers `openat2` e `mount_setattr`, e verifica ELF AArch64/little-endian, ausência de RPATH/RUNPATH e ausência de setuid. Ainda não foi executado contra um toolchain real.
- O workflow de recuperação usa apenas `workflow_dispatch`, timeout de 240 minutos e checkout ROCKNIX imutável em `3b9cb1f6bf48ee9ca0cf01edd9af52ca2a6b73fb`.
- A integração não inicia build por push. A ferramenta GitHub disponível nesta sessão não expõe uma operação de dispatch de workflow; a execução precisa ser iniciada pelo botão **Run workflow** na página do workflow.
- Link: https://github.com/Baltdh/Fire4nix/actions/workflows/r36h-rocknix-aarch64-toolchain-recovery.yml

### PRs
- PR #193: merged; não reabrir.
- PR #192: permanece aberta e draft, base `codex/r36h-runtime-loader-provenance-20261031`, head `codex/fire4nix-continuation-20261214`, HEAD verificado `8dc94be94fc35e9f53a733ac19d355fb9343a54e`.
- Não alterar a base da PR #192 para `main`: ela contém a cadeia longa de continuidade e não é equivalente à integração mínima da PR #193.

### Próximos gates
1. Disparar manualmente a recuperação do toolchain na branch padrão.
2. Acompanhar o run até conclusão; não tratar timeout/execução parcial como sucesso.
3. Validar artifact, manifesto SHA-256, proveniência ROCKNIX e executável `aarch64-rocknix-linux-gnu-gcc` com triple esperado.
4. Só então disparar o workflow Bubblewrap com o run ID real do produtor.
5. Validar artifact do probe e relatório ELF. Isso ainda não comprova user namespaces, execução de sandbox, integração WPE, EGL no dispositivo ou funcionamento no R36H físico.
6. Manter `ENABLE_BUBBLEWRAP_SANDBOX` desativado até testes runtime específicos e aprovação de segurança.

