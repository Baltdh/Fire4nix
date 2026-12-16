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
