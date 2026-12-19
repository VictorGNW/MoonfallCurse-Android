# Matriz de testes da versão 0.5.2

Os [testes no Edge 60](PROGRESSO.md) usaram o Moonfall FG. A validação em aparelho do [APK oficial](DEVELOPMENT_STATUS.md) continua pendente. Para conferir a [seleção automática](GPU_COMPATIBILITY.md), registre o driver que abriu o jogo e qualquer retorno ao driver do sistema.

| GPU | Vulkan | Foco | Estado |
|---|---|---|---|
| Mali-G615 MC2 | 1.3.247 | pacing, shaders, cache, bateria | Forge concluído no Moonfall FG. Comparar sistema e PanVK importado no APK oficial. |
| Mali-G57, G68 e G78 | Conferir por aparelho | PanVK automático com páginas de 4 KiB e sistema com 16 KiB | Pendente |
| Adreno série 600 | Conferir por aparelho | Turnip automático e comparação com o sistema | Pendente |
| Adreno 619 | 1.1.128 | recursos mínimos, Legacy, swapchain | Planejado |
| Xclipse 540 | A conferir | crash de inicialização, driver capabilities | Relato sem causa estabelecida |
| Outras GPUs | Varia | regressão e caminhos potentes | Não testadas aqui |

Para cada cenário, documentar SHA, API/driver, resolução, resultado e artefatos. Não realizar gameplay automatizado.
