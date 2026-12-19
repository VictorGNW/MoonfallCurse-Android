# Problemas conhecidos e triagem

| Sintoma | O que se sabe | Próxima verificação |
|---|---|---|
| O APK não contém uma mudança recente | O padrão atual acompanha o commit selecionado. Workflows antigos e refs informadas manualmente podem compilar outra revisão. | Comparar `BUILD_INFO.txt` com o SHA solicitado em [Actions](ANDROID_ACTIONS_BUILD.md). |
| O Android recusa a atualização | A versão declarada pela fonte pode ser anterior à instalada. | Registrar o erro e comparar application ID, versionCode e certificado. Preservar dados e saves. |
| O Forge recusa USA v1.1 | O empacotador atual acrescenta USA v1.1 ao catálogo EUR. Builds anteriores podem ter apenas EUR. | Conferir a [revisão do pacote](DEVELOPMENT_STATUS.md) e os dados do cartucho. |
| Pausas na primeira execução | O [diagnóstico histórico](DEVELOPMENT_STATUS.md) registrou misses PICA e atraso ao persistir o cache. O limite de tamanho mudou desde então. | [Comparar duas execuções](optimization/PIPELINE_CACHE.md) e correlacionar tempos de CPU e GPU. |
| PanVK faux123 2.0.0 pisca em “First frames” | No Edge 60, o NRI convertia o limite de 65.536 em zero e enviava áreas de renderização vazias. A correção limita o valor antes da conversão. | [Validar a abertura no APK recompilado](renderer/MOBILE_VALIDATION.md#panvk-e-a-tela-de-preparação) sem camada de diagnóstico. |
| “A file did not pass verification” | No APK de teste, o log indicou `artifact_integrity` em `libTriAevum.so`. O pacote tinha um hash desatualizado. A 0.5.2 oficial passou pela conferência. | Identificar o arquivo no log e comparar o [SHA-256 do APK](DEVELOPMENT_STATUS.md). Se a falha for na biblioteca, revisar o [empacotamento](BUILD_ANDROID.md) antes de investigar a ROM. |
| Frame Gen 2× abaixo de 60 FPS | A interpolação na CPU também consome tempo. O tempo de GPU dos quadros reais, isoladamente, não mede a frequência de apresentação. | Comparar Original e 2× na mesma cena. Registrar FPS apresentados, quadros reais e se a interpolação foi suspensa. |
| Textura HD cobre a tradução | A prioridade do RomFS depende do arquivo e do formato do pacote. | [Conferir os formatos](TRIAEVUM_ENHANCEMENTS.md) e comparar a mesma tela com a tradução sozinha e com o pacote HD ativo. |
| Crash em Xclipse 540 | Há relato sem causa confirmada. | Obter versão do driver, log nativo e última etapa concluída. |
| Inicialização em Vulkan 1.1 | O [caminho moderno](renderer/MODERN_VULKAN.md) solicita Vulkan 1.2. | Confirmar a seleção do [caminho de compatibilidade](renderer/LEGACY_VULKAN_1_1.md) e a criação da swapchain. |

## Histórico do CI

Em 18/12, a [verificação ARM64 do Forge](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50297935179) falhou ao compilar uma referência a `std::stop_token` com o NDK padrão do executor. A [verificação com NDK r29](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50298168879) passou. O workflow usa a mesma versão do NDK que a compilação nativa do renderizador.

Em 17/12, os testes de variantes, assinatura e o teste de sinais passaram no [Actions para Linux e Windows](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50204962228). Para uma atualização da instalação oficial, o APK e o pacote Forge ainda precisam das assinaturas originais.

Na [execução de 43bf8fe](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/48885973920), falhou `test_flavors` e houve erro adicional no Windows. Na [execução de 36fe5d3](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/44889432291), apareceram falhas de dependência Python, caminhos do Windows e loader. Reproduza o teste relevante no mesmo ambiente antes de atribuir a causa à alteração de uma branch.
