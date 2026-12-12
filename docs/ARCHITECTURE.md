# Como o Moonfall Curse executa um quadro

## Da instalação à apresentação

1. O publisher prepara o módulo de título ARM64, o runtime e o pacote do Forge. No aparelho, o Forge verifica os dados do cartucho e prepara os arquivos da instalação. Veja o [guia do port](../ports/android/MM3D.md).
2. A Activity e o SDL2 recebem entrada e eventos da janela. O host executa a simulação A32 recompilada e fecha a lista de desenhos.
3. Na apresentação paralela, a thread de renderização prepara as amostras visuais. A captura e a interpolação podem compartilhar [até duas auxiliares](optimization/FRAME_GENERATION_SAFETY.md). Leituras dependentes da memória do jogo e submissões mantêm a ordem necessária.
4. A ponte PICA encaminha os desenhos ao backend NRI/Vulkan. O [diagnóstico híbrido](renderer/HNR.md) permite conferir o que chega à submissão. A GPU desenha os quadros e a swapchain entrega a imagem à superfície Android.

## Onde investigar

| Sintoma | Ponto de partida |
|---|---|
| Instalação ou revisão recusada | `tools/triaevum_release/android_forge_package.py`, catálogo e logs do Forge |
| Janela ou driver | `ports/android/app`, `ports/android/runtime` e [compatibilidade](GPU_COMPATIBILITY.md) |
| Espera entre simulação e renderização | `tools/oot3d/native_game_runtime` e [apresentação paralela](TRIAEVUM_PARALLEL_PRESENTATION.md) |
| Pausa ao desenhar | `runtime/three_ds_recomp/src/fast` e [relatório de caches](optimization/PIPELINE_CACHE.md) |

Registre o SHA e o driver. O [estado por revisão](DEVELOPMENT_STATUS.md) identifica as extensões que dependem de outra linha de desenvolvimento.
