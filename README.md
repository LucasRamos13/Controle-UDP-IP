# Controle-UDP-IP

Controle em malha fechada do nível de um tanque **através da rede**, com um protocolo de comunicação confiável
construído sobre UDP. Trabalho da disciplina **Protocolos de Comunicação** do curso de Engenharia de Controle e
Automação da UFRGS.

## Problema

UDP não garante entrega, ordem nem ausência de duplicatas. O desafio era manter uma planta sob controle mesmo
assim: comandos perdidos ou repetidos não podem desestabilizar o nível, e o controlador precisa reagir em tempo real.

## O que faz

- **`serverProtocolos.c` (planta):** simula a dinâmica de um tanque com válvula de entrada e de saída (passo de
  10 ms), responde a comandos e desenha nível e ângulos das válvulas em tempo real.
- **`clientProtocolos.c` (controlador):** mantém o nível em 80% com um **PID** (com anti-windup condicional),
  enviando comandos de abertura e fechamento de válvula pela rede.
- **Protocolo sobre UDP:** mensagens texto (`OpenValve#`, `CloseValve#`, `SetMax#`, `GetLevel!`, `CommTest!`,
  `Start!`) com **número de sequência**; o cliente **reenvia** comandos sem confirmação, o servidor **descarta
  duplicatas** e limpa periodicamente o histórico de comandos já vistos.
- **Concorrência:** threads POSIX separadas para a planta, a recepção, a retransmissão, a limpeza e o gráfico,
  com mutexes protegendo o estado compartilhado.

## Tecnologias

C (POSIX), sockets UDP, `pthread`, `clock_gettime(CLOCK_MONOTONIC_RAW)` para temporização, Xlib para o gráfico.

## Como executar

> ⚠️ Os dois programas incluem `graph.c` (rotinas de desenho do gráfico com Xlib), que não está neste repositório.
> É preciso tê-lo na mesma pasta para compilar.

```bash
gcc serverProtocolos.c -o server -lpthread -lX11 -lm
gcc clientProtocolos.c -o client -lpthread -lX11 -lm
./server 9000            # planta
./client 127.0.0.1 9000  # controlador automático (PID)
./client 127.0.0.1 9000 'GetLevel!'  # modo manual: envia um único comando
```

## Minha contribuição

Protocolo, controlador PID, servidor da planta e concorrência.

## Estado

Concluído: versão entregue na disciplina (setembro de 2025).
