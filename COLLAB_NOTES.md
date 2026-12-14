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
