# Base móvel Android · guia de testes e forks

## Escolha da revisão

A principal `MM3D-Android` reúne as otimizações gerais do renderizador Android. A referência física anterior às mudanças de 17 e 18/12 é [b6901a47](https://github.com/VictorGNW/MoonfallCurse-Android/commit/b6901a47af680636ddc514aeedca09de82e3633c). O número de versão Android pode se repetir entre builds. Registre também o SHA do código.

| Área | Alteração | Limite |
|---|---|---|
| [Renderizador híbrido](HNR.md) | Materiais diretos para listas opacas e transparentes com origem validada. Reuso de associações de geometria e descritores. | A ordem dos desenhos é preservada. Combinações incompatíveis mantêm o caminho geral. |
| [Memória UMA](../optimization/MOBILE_UMA.md) | Reuso de uploads dentro do quadro e blocos de uniformes menores para programas elegíveis. | A seleção depende das propriedades de memória do dispositivo. |
| Texturas | Expansão integral em blocos, conversão NEON e divisão de texturas grandes em faixas. | A divisão requer capacidade disponível na fila. O caminho serial continua disponível. |
| [SGSR e FXAA](../optimization/GSR_EDGEDIR.md) | Variantes separadas para ampliação com e sem FXAA. | A composição depende da identificação do limite entre cena e interface. |
| [Preparação de pipelines](HNR.md) | Até 24 receitas lentas em ordem de custo. O carregamento compartilha fragmentos validados. | Um primeiro encontro com um shader novo ainda pode causar pausa. |

## Como partir desta base

Se o fork contém apenas a branch principal, execute estes comandos na raiz do clone do seu fork, com a árvore de trabalho limpa. Eles criam uma branch local de testes a partir da linha móvel.

```sh
git fetch https://github.com/VictorGNW/MoonfallCurse-Android.git refs/heads/MM3D-Android
git switch -c testes-mobile FETCH_HEAD
git rev-parse HEAD
```

Consulte a [receita de compilação](../../ports/android/MM3D.md) e o [guia de assinatura](../TRIAEVUM_ANDROID_RELEASE.md). Mantenha as chaves, os dados extraídos do jogo e os saves fora do Git. Para facilitar a comparação entre dispositivos, separe mudanças específicas de driver das otimizações gerais.

## Testes reproduzíveis

No Linux, use Bash, Python 3 e um compilador C++20. Instale os cabeçalhos Vulkan do Linux e defina `ANDROID_NDK_HOME` para os shaders. Se os cabeçalhos Vulkan estiverem fora do caminho padrão do compilador, defina `VULKAN_INCLUDE` com o diretório que contém `vulkan/vulkan.h` do host. Execute na raiz do repositório.

```sh
bash scripts/hnr/check-host.sh
bash scripts/hnr/check-gpu.sh
bash scripts/hnr/check-uma.sh
bash scripts/hnr/check-mobile.sh
```

O teste de GPU acima verifica contratos no host. Para testar a decodificação ARM64 em um aparelho autorizado com ADB, selecione o dispositivo em `ANDROID_SERIAL` e execute `bash scripts/hnr/check-uma.sh --android`. Esses testes não iniciam uma partida.

## Comparação de desempenho

No **Performance HUD** em modo **Completo**, confira o último campo da linha da GPU após iniciar o renderizador. Ele identifica o driver ativo, como `Mali r44p1`, `Qualcomm v822`, `Turnip 26.3.0` ou `PanVK 26.3.0-devel`. Ao testar um driver importado, confira esse campo mesmo depois de escolher o driver no menu. Se a versão não puder ser interpretada, registre o nome exibido e consulte o diagnóstico Vulkan.

Em Mali-G57, G68 e G78 com páginas de 4 KiB, **Driver da GPU → Automático** tenta o [PanVK faux123 v2.0.0](https://github.com/faux123/panvk-faux123-driver-rg556/releases/tag/v2.0.0) integrado. Dessas três, o autor testou apenas a G57. G68 e G78 precisam de validação em hardware. A G52 não consta na lista do autor e permanece no driver do sistema por padrão, assim como a G78AE, as demais Mali e os aparelhos com páginas de 16 KiB. Uma escolha manual anterior continua valendo.

O diagnóstico registra `panvk_bundled_2.0.0_selected` para o integrado e `panvk_imported_selected` para um ZIP manual. A versão Mesa exibida no HUD pode diferir da versão do pacote. Se aparecer `panvk_unavailable_using_system` ou `panvk_previous_startup_incomplete_using_system`, o jogo voltou ao driver do sistema. Cada opção tem um registro de falha próprio. Se o PanVK parar antes do primeiro quadro do jogo após a preparação, a próxima abertura usará o sistema. Selecione novamente a opção no menu para repetir o teste.

Nas builds com a [revisão de PanVK](PANVK.md), G77, G610, G615 e G710 com páginas de 4 KiB também podem testar o pacote integrado pelo menu. A escolha é manual. Consulte o guia para interpretar os contadores e medir a cadência sem consultas de tempo na GPU.

### PanVK e a tela de preparação

No Edge 60 (Android 17, Mali-G615 MC2), o PanVK faux123 2.0.0 informa 65.536 para `maxFramebufferWidth` e `maxFramebufferHeight`. A conversão direta para `nri::Dim_t` de 16 bits produzia zero. O NRI então reduzia a área de renderização dos anexos a 0 × 0. A correção em `nri_android_platform.cmake` limita os valores ao máximo representável antes da conversão e preserva as dimensões reais dos anexos.

Em 19/12/2026, a leitura de pixels com `TRIAEVUM_VULKAN_SCANOUT_PROBE` registrou apenas dois hashes alternados em 397 quadros PICA. Uma camada Vulkan temporária substituiu as áreas vazias pelas dimensões dos anexos ou da superfície. A abertura avançou e houve 252 hashes distintos em 264 quadros PICA. Numa execução separada, o NRI recompilado para ARM64 informou limite de 65.535 com PanVK e 16.384 com o driver r44p1.

Para validar o APK recompilado, confirme no HUD que o PanVK está ativo, observe a abertura sem a camada de diagnóstico e repita com o driver do sistema. Se a imagem ficar parada, compare os hashes durante uma sequência animada. Desative a leitura ao medir desempenho.

O evento `first_frame_presented` pode corresponder apenas à tela de carregamento. Em `First frames`, a espera inicial pelos programas terminou. O jogo já pode produzir imagens sob a tela de preparação. Para o PanVK faux123 v2.0.0, a primeira apresentação PICA aceita pelo Vulkan permite retirar a tela sem esperar dez quadros consecutivos abaixo de 100 ms. Isso pode expor pausas de primeira utilização. Os demais drivers mantêm o critério de estabilidade. A compilação de shaders permanece inalterada.

- `preparation_wait` informa quantos programas terminaram e se o upscaler está pronto. `preparation_first_frames` marca a transição.
- `first_pica_submitted` marca o envio no caminho protegido. `first_pica_scanout_presented` indica que o Vulkan aceitou uma apresentação com imagem PICA, possivelmente sob a tela de preparação.
- `preparation_complete` registra a saída. Só `first_game_frame_presented`, com uma imagem PICA posterior sem a tela de preparação, confirma a tentativa do PanVK. A aceitação pelo Vulkan não confirma o conteúdo exibido pelo painel.
- `startup_frame_fence_timeout` e `startup_acquire_timeout` identificam esperas de 250 ms antes de adquirir a imagem com o faux123 v2.0.0. O loop volta a processar eventos e tenta novamente. O limite se aplica a cada tentativa, sem forçar a reutilização de recursos em uso.

Compare com **Usar driver do sistema** no mesmo aparelho e registre o último evento. Se o painel continuar piscando após `first_game_frame_presented`, investigue a apresentação dos buffers pelo driver e pelo compositor.

1. Registre aparelho, GPU, driver, SHA, resolução, preset, interpolação e temperatura inicial. Use o mesmo save, percurso e duração.
2. Compare a primeira visita e a repetição com cache aquecido separadamente. Inclua cenas com transparências, sombras, vegetação e transições de interface.
3. Salve o log de cada sessão antes de abrir a próxima. Execute os comandos abaixo com nomes de saída distintos para cada revisão.

```sh
adb pull /sdcard/Android/data/org.triaevum.moonfallcurse/files/data/logs/native-stderr.log sessao.log
python3 scripts/hnr/frame_report.py sessao.log
```

Compare P50, P95 e P99 da GPU e confira as pausas de criação de pipelines. Os percentis apresentados são medianas de janelas de 240 quadros. Os passes têm amostragens distintas e seus tempos não devem ser somados. Confira também a imagem e a estabilidade térmica. Compartilhe o resumo após remover identificadores pessoais.

## Comparação entre sessões

Faça duas sessões manuais no mesmo trecho. Preserve o cache e os saves. Colete o primeiro log antes de reiniciar o aplicativo e o segundo após a repetição. Substitua os nomes de exemplo abaixo pelos arquivos que coletou.

```sh
python3 scripts/hnr/frame_report.py primeira.log
python3 scripts/hnr/frame_report.py segunda.log
python3 tools/android/shader_cache_report.py primeira.log segunda.log
```

- Observe o pior `sampled_stalls` e os campos `shader_ms` e `pipeline_ms`. São amostras de espera bloqueante na CPU. Os tempos da GPU e os intervalos de submissão têm medições próprias.
- Confira `prior`, `missing`, `local`, `local_vertices` e as tentativas de checkpoint. Um fragmento recuperado ainda pode exigir criação de pipeline. `deferred` conta adiamentos, `expired` conta receitas que esgotaram as tentativas. Um relatório parcial pode não ter os totais de encerramento.
- Para BCn, a disponibilidade do conversor é distinta do primeiro registro de um envio. A ausência do evento não comprova falha da GPU.
- Compare imagem, sombras, transparências, HUD, suspensão e retomada. Evite alterar configurações no meio da comparação. Preserve os logs brutos localmente.

## Validação de 18/12/2026

| Verificação | Resultado e escopo |
|---|---|
| [Compilação ARM64](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50249333072) | O NDK r29 compilou a revisão `e7870e99` e ligou o renderizador PICA/Vulkan/NRI. O teste do monitor conferiu as assinaturas Java e JNI. Essa compilação antecede as mudanças posteriores de Forge, ritmo e filas Vulkan. |
| [Verificação ARM64 incremental](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50298168879) | Em `da76af48`, o NDK r29 compilou o preparador de pipelines, o compilador AOT e o teste de mipmaps. Também verificou a sintaxe do limitador e da gravação periódica do cache. Essa etapa não instala o app. |
| [Catálogo do Forge](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50251107791) | As 72 entradas modernas e 35 de compatibilidade passaram na verificação. Em teste separado, um pacote sintético com 139 módulos manteve conteúdo idêntico com cache frio, cache aquecido e criação de threads bloqueada. |
| Transferência de mipmaps | Oito testes Vulkan em llvmpipe conferiram os bytes de RGBA8 e R32_UINT em 1×1, 63×17, 1×32 e 256×128. Nas imagens com mais de uma linha, o teste substituiu uma linha e verificou o restante. Máscaras sintéticas cobrem filas gráficas com e sem computação. |
| [Ritmo de apresentação](../optimization/ANDROID_FRAME_PACING.md) | A troca de limite reinicia as janelas. O teste isolado no host cobriu atraso e recuperação. Ainda é preciso medir latência, energia e estabilidade sob carga no Android. |

Ao testar no celular, confira o [histórico de pipelines](../optimization/PIPELINE_CACHE.md) e a [memória compartilhada](../optimization/MOBILE_UMA.md). Compare o maior bloqueio por quadro e a recorrência das pausas. Registre também quais filtros estavam ativos e se houve limitação térmica. Um pico de RSS descreve o processo inteiro, inclusive alocações anteriores à janela.

## Evidência disponível em 13/12/2026

No Edge 60 com Mali-G615 MC2, a revisão **d9b4fff7** registrou 9.360 quadros em 39 janelas. O quadro na GPU teve P50 de 25,628 ms, P95 de 30,601 ms e P99 de 33,833 ms pelo método acima. O log registrou 28 eventos de criação lenta de pipelines, com pico de 859,1 ms. A sessão teve 1.167.534 desenhos no caminho de materiais das listas de cena. O contador de mipmaps divididos ficou em zero.

Na revisão **b6901a47**, passaram a compilação ARM64, os testes de host da ponte Vulkan, a validação SPIR-V das variantes de composição e os testes de cache e de persistência do histórico. A instalação por ADB foi verificada pelo hash do APK. O save verificado manteve o mesmo conteúdo.

A [primeira medição de b6901a47](../PROGRESSO.md) abrange 7.440 quadros. A mediana dos P50 de GPU por janela foi de 21,778 ms. No quadro 6.264, a espera pela criação do pipeline passou de um segundo. Ainda faltam uma comparação controlada entre revisões, testes prolongados e validação física em Adreno e Xclipse. Não há ganho de FPS confirmado para essa revisão.

## Testes de host em 17/12/2026

No Mesa llvmpipe com LLVM 19, os modos de materiais diretos e complexos passaram em 4.096 casos cada. A referência escalar passou a dividir por 255 como o avaliador de produção. Isso eliminou as 22 divergências de arredondamento sem ampliar a tolerância. As cinco cópias de textura somaram 614.400 pixels sem diferenças.

O teste procedural original excedia o limite de 30 segundos por envio. Os lotes menores preservam as 60 configurações. Com o compilador padrão, a execução atingiu o antigo limite total de 180 segundos. Com a opção de diagnóstico do Mesa abaixo, as 1.920 amostras passaram sem diferenças em 124 segundos. O limite total passou para 600 segundos e o limite por envio foi mantido. Com o novo limite e o compilador padrão, as mesmas 1.920 amostras passaram em 236 segundos com erro máximo zero.

Em uma árvore CMake dos testes TEV já compilada, use os comandos abaixo. A variável do Mesa vale apenas para o segundo comando.

```sh
ctest --test-dir "$TEV_BUILD" -R '^pica_(tev_gpu|tev_direct_materials|tev_complex_materials|texture_copy_derive_gpu)$' --output-on-failure
GALLIVM_PERF=nopt ctest --test-dir "$TEV_BUILD" -R '^pica_proctex_gpu$' --output-on-failure
```

A [compilação nativa ARM64](https://github.com/VictorGNW/MoonfallCurse-Android/actions/runs/50207120117) da revisão `7be8826` passou com o NDK r29, inclusive na ligação do renderizador PICA/Vulkan/NRI. O artefato contém apenas o registro da compilação e o inventário das bibliotecas.

Os testes de imagem verificam cálculos em Vulkan por software. O desempenho e a imagem em Android exigem medições no aparelho.

## Validação após a versão 0.5.2

- `scripts/hnr/check-gpu.sh` verifica em host a seleção explícita e automática do Vulkan 1.1 com perfis sintéticos de Mali, Adreno e Xclipse, a preferência pelo caminho moderno e o isolamento das exceções para Adreno 610 e Xclipse 540. O teste do pool alterna dois slots durante 100 mil ciclos, varia dimensões e pressão, e verifica o saldo de alocações e o descarte ao encerrar.
- `scripts/hnr/check-host.sh` verifica o limite térmico simulado e compara a execução com duas auxiliares à referência. `scripts/hnr/check-mobile.sh` valida os shaders nas versões Vulkan aplicáveis.
- Ainda é necessário medir em aparelhos reais. Compare sessões manuais de duração, cena, resolução e brilho equivalentes, com o cache aquecido. Registre tempos de quadro p95 e p99, esperas de pipeline, RSS, estado térmico e energia por minuto quando houver sensor. Separe a primeira abertura após troca de driver das demais. Confira os primeiros quadros e o retorno do segundo plano com o driver de sistema e com cada alternativo compatível. Os testes sintéticos não medem consumo, vazamentos do driver ou estabilidade da apresentação física.
