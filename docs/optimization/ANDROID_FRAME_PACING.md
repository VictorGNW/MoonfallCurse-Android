# Frame pacing Android

## Espera no fim do intervalo

O limitador mantém um relógio absoluto. A primeira parte da espera usa `sleep_until`. A parte final usa espera ativa por até 500 µs ou um oitavo do período, o que for menor. A simulação mantém o relógio próprio.

Desde 18/12/2026, o modo automático pode reduzir essa margem quando o Android informa estado térmico severo ou superior. Após 16 esperas com suspensão, a margem considera o maior atraso ao acordar no bloco atual e no anterior, com folga de 50 µs e limites de 100 a 500 µs. Um atraso aumenta a margem já na próxima espera. Uma troca de limite reinicia a coleta e a recuperação térmica restaura o comportamento normal.

Para ensaios controlados, a variável de processo `TRIAEVUM_ANDROID_ADAPTIVE_SPIN=0` fixa a margem original e `=1` permite a adaptação em qualquer estado térmico. Sem a variável, vale o modo automático. A opção é lida no primeiro uso do processo.

## Leitura das janelas

O [relatório de quadros](../../scripts/hnr/frame_report.py) agrupa por intervalo-alvo. `TRIAEVUM_PACING` cobre 120 intervalos entre chamadas de apresentação. `within_2ms` conta quantos ficaram a até 2 ms do alvo. `window_spin_ms` e `window_sleep_ms` são tempos acumulados de espera na janela. `short_spins` conta as esperas com margem reduzida. O pico de RSS em KiB abrange a vida do processo. Os eventos de atraso de apresentação têm limitação de frequência e não representam uma contagem exaustiva.

Em teste isolado no Linux a 60 Hz, com a política Android compilada para o host, três janelas consecutivas registraram 47,041 ms, 21,705 ms e 48,901 ms de espera ativa. Somente a janela central recebeu o sinal térmico sintético. Os 360 intervalos ficaram dentro da tolerância de 2 ms. O teste não executou o jogo. Para avaliar o efeito em bateria e latência, siga o [protocolo de energia](ENERGY_TEST_PROTOCOL.md) em cada dispositivo.

## Critérios de integração

- Determinar quem já controla o ritmo: SDL, runtime, NRI, apresentação Vulkan ou Swappy.
- Nunca adicionar pacers simultâneos sem remover/conciliar o responsável atual.
- Separar simulação, renderização, frame generation e apresentação para não alterar velocidade de jogo.
- Medir tempo entre apresentações e latência de input, não apenas FPS médio.
- Avaliar extensões e Swappy só se integração e testes mostrarem benefício.
Fonte: https://developer.android.com/games/sdk/frame-pacing/

## Recuperação da interpolação fixa no Android

O controle adaptativo dos modos 2× e 3× observa intervalos entre apresentações. A simulação continua a 30 Hz. Em cada bloco de 12 intervalos, o controle suspende a interpolação se a média e pelo menos seis intervalos atingirem 95% do período nativo (cerca de 31,67 ms). Assim, alternar entre 17 e 33 ms ainda permite interpolar.

O modo `latest_frame` pode apresentar apenas 30 vezes por segundo. Exigir 90 intervalos seguidos próximos da meta de 60 ou 90 Hz impedia a recuperação nessa situação. Além desse caminho rápido, o controle agora tenta retomar a interpolação após 180 intervalos com média de até 35 ms e no máximo 10% acima de 41,67 ms. Esses limiares são uma escolha inicial para validação em hardware.

Na branch após a 0.5.2, se a primeira janela de 12 intervalos após a retomada voltar à sobrecarga, a nova tentativa por cadência nativa passa de 180 para 360 e depois 720 intervalos, com limite de 720. A 30 Hz isso corresponde a cerca de 6, 12 e 24 segundos. Uma janela útil restaura o intervalo inicial. A recuperação rápida por 90 intervalos continua disponível. Uma mudança de taxa ou pausa acima de 250 ms reinicia o controle.

O comando `python3 scripts/hnr/frame_report.py native-stderr.log` separa transições por taxa e informa quantas pausas registradas ultrapassaram 100 e 1.000 ms. O Android limita os registros de pausa a um por segundo. Para contar esperas de pipeline, consulte também `frames_over100` e `frames_over1000` do resumo de encerramento.

Confira as transições em `TRIAEVUM_INTERPOLATION_BUDGET`. Para isolar o custo do controle em um teste, use `TRIAEVUM_ANDROID_ADAPTIVE_INTERPOLATION=0` com o modo 2× ou 3× selecionado. Compare a mesma cena e registre intervalos P95/P99 e tempos de GPU. A taxa de apresentação sozinha não mede quantas imagens intermediárias são visualmente distintas.
