# PanVK no Moonfall Curse para Android

Esta revisão do [MoonfallCurse-Android](https://github.com/VictorGNW/MoonfallCurse-Android/tree/d958b91c9115e4cbc65e1b6550db69d93c632df7) mantém o pacote faux123 2.0.0 já integrado. As mudanças estão no carregador, no renderizador Vulkan/NRI e na seleção do Forge. As opções novas exigem uma build com a revisão.

Para testar as mudanças internas, use o [APK de teste com o renderizador recompilado](../ANDROID_ACTIONS_BUILD.md#teste-com-o-renderizador-panvk-recompilado) identificado por `PanVK-Renderer`. O artefato `PanVK-Loader` preserva o renderizador da versão 0.5.2. Ambos usam `org.triaevum.moonfallcurse.test` e podem ter certificados de depuração diferentes. Preserve os dados de teste antes de trocar de APK.

## Seleção e recuperação

| Mali detectada pelo sistema | Páginas do Android | Seleção automática | PanVK integrado |
|---|---|---|---|
| G57, G68, G78 | 4 KiB | Tentativa de PanVK, como antes | Experimental |
| G77, G610, G615, G710 | 4 KiB | Sistema | Teste manual |
| Outras, inclusive G52 e G78AE | 4 KiB | Sistema | Indisponível |
| Qualquer modelo | 16 KiB | Sistema | Indisponível |

No Edge 60 com G615 e páginas de 4 KiB, abra **Driver da GPU → Testar PanVK faux123 2.0.0 integrado (experimental)**. Reinicie o jogo e confira o último campo da GPU no HUD completo. Em aparelhos com ADB, `adb shell getconf PAGE_SIZE` informa o tamanho de página em bytes. O binário integrado tem alinhamento de 4 KiB. O aplicativo conserva a opção de importar um ZIP compatível e as preferências existentes.

O carregador cria uma instância com o candidato antes de direcionar Vulkan, SDL e NRI para ele. Verifica a identidade Mesa, Vulkan 1.2, a superfície Android e a extensão de swapchain. Para PanVK, também consulta se o driver aceita as combinações de uso reais de cor RGBA8, sombra R32_UINT com operações atômicas e profundidade que permite amostragem e cópia. Se D32 não aceitar esses usos, a seleção tenta D32 com stencil e depois D24 com stencil. A preparação e o jogo usam a mesma ordem.

Uma recusa registra `panvk_unavailable_using_system`. Uma inicialização interrompida antes da apresentação do primeiro quadro do jogo pode causar `panvk_previous_startup_incomplete_using_system` na próxima abertura. Se necessário, escolha **Usar driver do sistema**. O teste não substitui arquivos do Android. O cache de pipelines permanece separado por driver.

## O que as fontes mostram

- O [faux123](https://github.com/faux123/panvk-faux123-driver-rg556/tree/59ba7584074e0917cfeed9b35e7bfbab7bffb7e0) adapta o PanVK do Mesa à interface de kernel `mali_kbase` e aos buffers de janela do Android. A [versão 2.0.0](https://github.com/faux123/panvk-faux123-driver-rg556/releases/tag/v2.0.0) relata testes do autor em G57, G77, G610, G615 e G710. Isso não certifica o Moonfall em cada combinação de GPU, kernel e compositor. G68 e G78 não constam nessa lista. Parte das alterações do driver está em repositório privado.
- Na base pública do Mesa indicada pelo autor, [a criação do pool](https://github.com/chaotic-cx/mesa-mirror/blob/5a07217f034b/src/panfrost/vulkan/panvk_vX_descriptor_set.c#L333-L416) reserva estruturas de CPU e armazenamento de descritores segundo as capacidades pedidas. A [consulta de recursos](https://github.com/chaotic-cx/mesa-mirror/blob/5a07217f034b/src/panfrost/vulkan/panvk_vX_physical_device.c#L384) condiciona FP16 à arquitetura, e o [período dos timestamps](https://github.com/chaotic-cx/mesa-mirror/blob/5a07217f034b/src/panfrost/vulkan/panvk_vX_physical_device.c#L996-L999) pode ser zero. O aplicativo consulta os valores que o binário carregado anuncia.
- O [MaliPeanutGPT](https://github.com/Elphari97/MaliPeanutGPT/tree/c785f3cd55563b0d46c423310c5b557ee8054e91) descreve validação primária em uma Immortalis-G925 com driver ARM do sistema. O [código de negociação](https://github.com/Elphari97/MaliPeanutGPT/blob/c785f3cd55563b0d46c423310c5b557ee8054e91/dm/gfx/vk_android/vka_dev.c#L460-L535) distingue PanVK e ARM proprietário e confere extensão, limite e função de push descriptors. O Moonfall adota esse critério no conversor de texturas. As soluções de memória e de shaders específicas daquele emulador não foram importadas.

## Custos e limites

- **Descritores Vulkan diretos.** Em PanVK moderno no Android, cada slot começa sem reserva. Na primeira necessidade, o pool comporta 64 conjuntos. As capacidades acumuladas seguintes são 256, 1.024, 2.048 e 4.096. Um bloco ocioso por 120 reutilizações do slot pode ser liberado após a sinalização da cerca. O NRI mantém pools próprios. O crescimento sob demanda pode deslocar trabalho para o primeiro uso.
- **Desenhos NRI.** Dois conjuntos imutáveis podem ser reutilizados dentro do mesmo comando, escopo, frame e pool. Trocar de pipeline com layout compartilhado permite religar um conjunto somente se os 31 recursos coincidirem. A troca ainda restaura o pipeline, as constantes e o estado dinâmico. O contador de trocas é um subconjunto das escritas evitadas.
- **Samplers.** Texturas com estados idênticos compartilham objetos do dispositivo, incluindo filtro, endereçamento, anisotropia e LOD. A inclusão de novos estados para texturas comuns para ao atingir 256 entradas ou um oitavo do limite do dispositivo, o menor dos dois. Estados adicionais usam objetos privados. Cópias de GPU mantêm a política anterior.
- **Texturas BCn de pacotes HD.** Com ASTC LDR, Int8 e compute compatíveis, o conversor usa FP16 quando disponível. PanVK pode usar FP32 quando falta FP16. Os dois shaders usam o mesmo empacotamento ASTC 4×4. O caminho rápido envia dois buffers por mip com `VK_KHR_push_descriptor` quando a extensão, a função, o limite e o layout permitem. O caminho convencional usa conjuntos alocados. O envio direto mantém o orçamento de 128 mips por slot. O fallback em RGBA e o controle de desativar a transcodificação BCn permanecem disponíveis.
- **Tempo de GPU.** O NRI aceita período zero sem converter infinito para inteiro. A correção anterior para dimensões de 65.536 permanece. As duas formas de obter o NRI passam pela mesma sequência de patches para impedir gravações concorrentes.

## Como comparar no aparelho

1. Registre aparelho, Android, GPU, driver ativo, páginas, resolução, modo de apresentação, pacote de texturas e temperatura inicial. Compare sistema e PanVK. Para isolar o código, compare também as duas revisões usando o mesmo PanVK.
2. Repita o mesmo trecho e duração, separando primeira abertura e cache aquecido. Verifique tela inicial, sombras, transparências, vegetação, texturas distantes, retomada após suspensão e sessões prolongadas. O README do faux123 registra falhas intermitentes num teste de desenho indireto. O efeito no jogo ainda é desconhecido.
3. Guarde o log de cada sessão antes da próxima abertura. Em um aparelho autorizado com ADB, execute na raiz do projeto para o pacote de teste. Para o aplicativo oficial, remova o sufixo `.test` do identificador.

```sh
adb pull /sdcard/Android/data/org.triaevum.moonfallcurse.test/files/data/logs/native-stderr.log sessao.log
python3 scripts/hnr/frame_report.py sessao.log
```

| Campo | Interpretação |
|---|---|
| `panvk_timestamp_bits` | Zero indica que a fila gráfica não oferece timestamps. Use a cadência de submissão e as esperas da CPU. |
| `panvk_peak_sets_per_slot`, `panvk_capacity_total` | Pico em um slot e capacidade atual somada dos pools Vulkan diretos. |
| `descriptor_sets_cross_pipeline` | Escritas evitadas entre pipelines no NRI. Já entram em `descriptor_sets_saved`. |
| `panvk_sampler_hits`, `panvk_sampler_created` | Reutilizações e criações de samplers das texturas comuns. |
| `astc_encoder`, `astc_descriptors` | Precisão escolhida e caminho efetivo de descritores do conversor. |
| `panvk_rgba_bytes`, `panvk_astc_bytes` | Bytes acumulados das conversões registradas, incluindo reenvios. Não representam a memória residente. |

Em builds de diagnóstico, defina `TRIAEVUM_PANVK_DESCRIPTORS=0` no ambiente do processo antes da criação do dispositivo para comparar com os pools fixos, samplers privados, NRI sem reutilização entre pipelines e conversão com conjuntos convencionais. O seletor de precisão permanece independente. `TRIAEVUM_DISABLE_BCN_TRANSCODING=1` desativa a conversão. Compare P95/P99 de submissão, pausas, aquecimento, pico de memória e qualidade visual. Consulte também a [validação móvel](MOBILE_VALIDATION.md).

## Evidência desta revisão

O teste de link do renderizador e o carregador compilaram para ARM64 com NDK r29 e API 29. Passaram os testes de seleção de driver, de início da apresentação, das políticas de recursos e dos relatórios. Em Vulkan por software com llvmpipe e a camada de validação, 16.384 alocações em dois slots chegaram a 4.096 conjuntos por slot e a reserva voltou a zero após inatividade. Uma sequência sintética com 4.096 solicitações e 256 estados de sampler reutilizou 3.840 objetos.

Em 60 imagens sintéticas, o decodificador independente libastcenc aceitou 113.670 blocos por precisão. Para cada precisão, os caminhos por pool e por push produziram os mesmos bytes. O teste de FP32 desabilitou a função shaderFloat16. A diferença absoluta média entre os canais decodificados nas duas precisões foi 0,012 na escala de 0 a 255. Os dados RGBA somaram 7.185.460 bytes e os blocos ASTC, 1.818.720 bytes. O custo de conversão e a compressão com perdas podem afetar a experiência no aparelho.

Faltam testes do jogo em Mali física com este código. Não há ganho de FPS, latência ou consumo de bateria confirmado.
