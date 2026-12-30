# Guia para o Claude: controle da TV LG no PC

Fale com a pessoa na língua dela, em termos simples.

## Antes

1. Sem root na TV, siga o [ROOT.md do tela-lgtv](https://github.com/disnu/tela-lgtv/blob/main/ROOT.md). Nunca peça senha no chat: use a chave `~/.ssh/lgtv`.
2. Pergunte o IP da TV, o número do HDMI do PC e se a pessoa quer o microfone.
3. O microfone precisa do VB-Cable, um driver de terceiros que pede para reiniciar e muda o microfone padrão do Windows. Diga isso e só baixe com um sim, da página oficial (vb-audio.com).
4. Os botões verde e vermelho precisam do [tv-no-hdmi](https://github.com/disnu/tv-no-hdmi). Ofereça instalar junto.

## Instalar

```sh
tar cf - tv | ssh -i ~/.ssh/lgtv root@IP 'rm -rf /tmp/ctl && mkdir -p /tmp/ctl && cd /tmp/ctl && tar xf - && sh tv/instalar.sh HDMI'
```

Rode em Bash ou no Prompt de Comando: o PowerShell 5 estraga o arquivo no `|`. A primeira conexão SSH precisa ter sido aceita antes, porque o mod usa `BatchMode` e não responde perguntas. No PC, a pessoa cola o `.wh.cpp` no Windhawk, compila e põe o IP nos ajustes.

Confira, com a TV na entrada do PC: `netstat -ltn | grep 47399` na TV e uma conexão estabelecida no PC. Depois peça para a pessoa testar verde, amarelo, azul, microfone e vermelho. Não mande teclas nem troque de entrada se ela estiver assistindo algo.

## Como funciona

- O PC conecta na TV (TCP 47399) e diz a cada 3 s `ON <minutos>`, `OFF` ou `SAI` (mexeram no mouse de verdade). Sem notícia por 12 s, a TV toma o controle de volta.
- A TV manda uma letra: `V` verde, `R` vermelho, `M` abrir a ligação do mouse. Só então o mod abre `ssh ... cat /tmp/mouse-pc`.
- Nesse canal vão eventos de 16 bytes (`<IIHHi`), como os do Linux de 32 bits. Tipos próprios: `0xF0` mouse ligou ou desligou, `0xF1` 480 bytes de voz (16 kHz, mono, 16 bits), `0xF2` microfone ligou ou desligou.
- `V` e `R` viram a mensagem `TvNoHdmi.Trocar` para a janela `TvNoHdmi`, do outro mod.

## O que já aprendemos (webOS 10.3.2)

- `event3` é o controle. O programa o segura com `EVIOCGRAB` e devolve à TV, por outro `event`, o que não é do PC.
- A TV só lê o movimento com a seta dela na tela, então pedimos direto a `com.webos.service.mrcu`.
- A voz vem do `hidraw0`, relatório `0xfe`: dois quadros mSBC de 57 bytes, nas posições 6 e 66, decodificados com a `libsbc` da TV. Sem `restartTimer` a cada 4 s, a TV corta em 10 s.
- Enquanto fala, o controle **não manda movimento**. É limite dele: por isso o mouse desliga.
- `luna-send` sem `</dev/null` trava em SSH ou script. Use também `timeout`.
- As respostas do serviço de voz trazem chaves da TV: não mostre nem guarde.
