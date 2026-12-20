# Compatibilidade de GPUs — evidência por dispositivo

## Drivers incluídos na 0.5.2

O APK oficial inclui **Turnip 26.3.0** e **PanVK faux123 2.0.0**. A seleção automática depende da GPU detectada pelo driver do sistema e, para o PanVK, do tamanho de página do Android. Escolhas manuais têm prioridade.

| Aparelho | Seleção automática |
|---|---|
| Adreno série 600 | Turnip integrado |
| Mali-G57, G68 ou G78 com páginas de 4 KiB | Tentativa experimental com PanVK integrado |
| Mali-G52, G78AE, G615 e demais Mali, incluindo sistemas com páginas de 16 KiB | Driver do sistema |
| Demais Adreno, Xclipse e outras GPUs | Driver do sistema |

No **Edge 60 com Mali-G615**, abra **Driver da GPU → Importar ZIP do PanVK** para testar um pacote compatível de procedência confiável. O driver integrado não é selecionado automaticamente nesse modelo. Confira o driver ativo no painel completo de desempenho. Se a tentativa de inicialização falhar, o aplicativo pode retornar ao driver do sistema na próxima abertura.

Cada driver mantém seu próprio cache de pipelines. A primeira execução após uma troca pode demorar. Compare a mesma cena também na segunda sessão. Consulte os [detalhes do carregamento](../ports/android/MM3D.md#custom-vulkan-drivers-on-android-arm64).

## Builds com a revisão de PanVK

Em sistemas de **4 KiB** com Mali-G77, G610, G615 ou G710, o menu **Driver da GPU** também oferece **Testar PanVK faux123 2.0.0 integrado (experimental)**. A seleção automática continua no sistema. O pacote integrado permanece indisponível em sistemas de 16 KiB. Veja [como confirmar o driver e comparar resultados](renderer/PANVK.md).

## Evidência em aparelhos

O caminho moderno solicita Vulkan 1.2. A [compatibilidade Vulkan 1.1](renderer/LEGACY_VULKAN_1_1.md) é experimental. A [matriz de testes](TEST_MATRIX.md) separa o que já foi observado das verificações pendentes.

| Arquitetura | Evidência | Situação |
|---|---|---|
| Mali-G615 MC2, driver r44p1 | Edge 60, Android 17, Vulkan 1.3.247 | Jogo inicia; hitches e shader misses a investigar |
| Adreno 619, Vulkan 1.1.128 | Dispositivo disponível para teste | Sem validação confirmada; depende de Legacy ou compatibilidade efetiva |
| Xclipse 540 | Relato de crash | Causa desconhecida; investigar logs e extensão/feature em uso |
| Adreno 610 | Testes de inicialização ainda necessários | Comparar driver do sistema e Turnip apenas em builds compatíveis |
| Outras GPUs | Sem dados | Não testado; não declarar incompatível |

Consultar Vulkan features/extensions/limits/formats em vez de hardcode por modelo; isolar workarounds por driver. Preservar caminhos rápidos em dispositivos potentes. Atualizar cada linha com build, driver e logs antes de afirmar compatibilidade.
