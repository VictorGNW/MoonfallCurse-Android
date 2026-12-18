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
