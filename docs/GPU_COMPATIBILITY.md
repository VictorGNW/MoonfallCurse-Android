# Compatibilidade de GPUs — evidência por dispositivo

Consulte a [matriz de testes](TEST_MATRIX.md) para planejar a próxima validação. O caminho moderno solicita Vulkan 1.2. A disponibilidade de Turnip e do [perfil Vulkan 1.1](renderer/LEGACY_VULKAN_1_1.md) depende da revisão. Os registros abaixo são históricos.

| Arquitetura | Evidência | Situação |
|---|---|---|
| Mali-G615 MC2, driver r44p1 | Edge 60, Android 17, Vulkan 1.3.247 | Jogo inicia; hitches e shader misses a investigar |
| Adreno 619, Vulkan 1.1.128 | Dispositivo disponível para teste | Sem validação confirmada; depende de Legacy ou compatibilidade efetiva |
| Xclipse 540 | Relato de crash | Causa desconhecida; investigar logs e extensão/feature em uso |
| Adreno 610 | Testes de inicialização ainda necessários | Comparar driver do sistema e Turnip apenas em builds compatíveis |
| Outras GPUs | Sem dados | Não testado; não declarar incompatível |

Consultar Vulkan features/extensions/limits/formats em vez de hardcode por modelo; isolar workarounds por driver. Preservar caminhos rápidos em dispositivos potentes. Atualizar cada linha com build, driver e logs antes de afirmar compatibilidade.
