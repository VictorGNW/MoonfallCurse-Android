# Estado do Moonfall Curse Android

Revisão documental de 13/12/2026. Os identificadores abaixo fixam o código analisado antes desta atualização. Para identificar uma instalação, consulte o manifesto do APK e o SHA registrado na build.

## Onde está cada mudança

| Base de código | Estado verificado | O que falta |
|---|---|---|
| [Base móvel · b6901a47](https://github.com/VictorGNW/MoonfallCurse-Android/commit/b6901a47af680636ddc514aeedca09de82e3633c) | Variante mc, ARM64, 0.5.0-alpha.2. Materiais nativos, memória UMA, SGSR, FXAA e histórico de pipelines. APK assinado e instalado no Edge 60. [7.440 quadros medidos em jogo](PROGRESSO.md). | [Comparar partidas](renderer/MOBILE_VALIDATION.md) e validar outros dispositivos. |
| [MM3D-Android · 3654d34](https://github.com/VictorGNW/MoonfallCurse-Android/tree/3654d34549ef5d0cb086940f366791c6b56d1acf) | Gradle usa `mc`, ARM64, API mínima 29. [Metadados](../titles/mm3d/android.json) em `0.5.0-alpha.1`. Catálogo EUR. O backend moderno solicita Vulkan 1.2. | Verificar a versão e a assinatura antes de instalar sobre um APK publicado. |
| [PR #12](https://github.com/VictorGNW/MoonfallCurse-Android/pull/12) | Integrado. Diagnóstico híbrido, trabalho em shaders e pipelines, captura e interpolação com auxiliares adaptativas. | Medir latência, consumo e regularidade dos quadros com o mesmo SHA. |
| [PR #11](https://github.com/VictorGNW/MoonfallCurse-Android/pull/11) | Integrado. O workflow de artefato usa `3386942` por padrão. | Informar a revisão de teste em [source_ref](ANDROID_ACTIONS_BUILD.md). |
| [PR #2 · 36fe5d3](https://github.com/VictorGNW/MoonfallCurse-Android/pull/2) | Fechado sem merge. Receita USA v1.1, mensagens EN/FR/ES, seleção de região e testes do empacotador. | Integrar os testes e verificar que o Forge aceita a revisão correta e rejeita combinações inválidas. |
| [PR #10 · 43bf8fe](https://github.com/VictorGNW/MoonfallCurse-Android/pull/10) | Fechado sem merge. Metadados em `0.5.0-alpha.2`. Inclui Turnip, SGSR, presets móveis, transcodificação BCn e trabalho experimental em Vulkan 1.1 e geometria. | Conciliar com o agendador, os caches e o backend da principal. Verificar o CI e validar os caminhos por GPU. |

A [publicação de desempenho móvel](https://github.com/VictorGNW/MoonfallCurse-Android/releases/tag/v0.5.0-alpha.2-mobile-performance) é uma referência de distribuição. Uma tag, a versão em Gradle e o título de uma Release podem divergir. Confira os arquivos do APK em questão antes de atribuir recursos a ele.

## Execução na principal

- O [diagnóstico híbrido](renderer/HNR.md) observa os desenhos. A submissão passa por `SubmitPicaDraw`. O roteamento sintético nos testes de CPU ainda não substitui a renderização PICA.
- A [interpolação](optimization/FRAME_GENERATION_SAFETY.md) prepara amostras visuais na CPU e a GPU desenha os quadros. No modo automático, até dois núcleos rápidos estimados usam zero auxiliares, três usam uma e quatro ou mais usam duas. A simulação A32 mantém sua ordem.
- O [relatório de shaders](optimization/PIPELINE_CACHE.md) separa ausência de artefatos, compilação SPIR-V e persistência do cache NRI. Um miss isolado não identifica a causa de uma pausa.

## Como evitar conflitos na integração

As revisões `36fe5d3` e `43bf8fe` têm conteúdo idêntico em `android_usa_v11.json`, `mm3d_ui.rs` e `android_forge_package.py`. Preserve uma cópia de cada mudança. Confira a região em `oot3d_native_a32_window_setup.cpp` e incorpore os casos de `test_android_forge_package.py` do PR #2. Os testes não são idênticos nas duas linhas.

Revise separadamente as alterações de runtime. Compare o caminho de criação de pipelines, a invalidação de caches e o agendador de apresentação antes de resolver trechos sobrepostos. Mantenha uma descrição comum nos READMEs e registre diferenças por revisão aqui. Atualize a tabela quando o código entrar na principal.

## Diagnóstico histórico de 22/11/2026
- Motorola Edge 60, Android 17, Dimensity 7300, Mali-G615 MC2, Vulkan 1.3.247, driver r44p1.
- Build 0.5.0-alpha.2 (500102), Forge instalado, primeiro frame em ~4,8 s.
- Sessões de ~126 e ~250 s terminadas pelo usuário, sem crash registrado nesses logs.
- Misses TRIAEVUM_FRAGMENT_ARTIFACT_MISS e Native PICA AOT.
- Frame pacing ~33,33 ms, hitches de até ~114,9 ms e submit máximo ~275 ms.
- Flush NRI adiado ~171 MB acima de limite ~134 MB; RSS ~1,7–2,1 GiB.
- Avisos guest patch, fullscreen SDL, máscaras de grama e materiais de reflexo.
- Adreno 619 (Vulkan 1.1.128): teste planejado, sem resultado confirmado.
- Xclipse 540: crash reportado, causa não estabelecida.

## Revisão estática do runtime Vulkan

- A principal já grava o cache NRI em segundo plano. A gravação periódica consulta o tamanho antes de copiar o cache para a RAM e pula snapshots acima
  do limite de persistência atual. O fechamento continua inspecionando o
  snapshot para decidir se deve descartar um cache antigo.
- Misses de artefatos fragment PICA são registrados uma vez por identidade de
  shader e estágio em cada sessão do renderizador. A resolução via pack e o
  fallback de compilação continuam iguais.
- O aviso histórico de ~171 MB usava outro limite. Ainda faltam medições de RSS, latência de submit e frame pacing no Android após a alteração.
