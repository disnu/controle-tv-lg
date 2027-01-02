# Controle da TV LG no PC

O controle da TV LG vira **mouse e microfone** do PC ligado no HDMI. Funciona só na entrada do PC: no resto da TV, o controle continua normal.

| Botão | O que faz |
|---|---|
| Verde | Joga a imagem do PC para a TV * |
| Vermelho | Volta aos monitores * |
| Amarelo, ou segurar OK por 1,5 s | Liga e desliga o mouse |
| OK, com o mouse ligado | Clique |
| Azul, com o mouse ligado | Botão direito |
| Rodinha, setas, números, Voltar, play/pause | Rolagem e teclas (Voltar é Esc) |
| Volume e mudo | Mexem no volume do Windows, mesmo com o mouse desligado |
| Microfone | Segure para falar. O mouse desliga e volta com o amarelo |

\* Precisa do mod [tv-no-hdmi](https://github.com/disnu/tv-no-hdmi). O mouse, o microfone e o volume do Windows só funcionam com a imagem **só na TV**. Sem esse mod, use Windows+P > "Somente segunda tela".

## Escolher o que usar

Cada função tem uma chave na aba **Settings** do mod, no Windhawk. Mude e salve: vale na hora, sem mexer na TV. Com a chave desligada, o botão continua sendo da TV.

| Chave | De fábrica |
|---|---|
| Mouse (amarelo) | Ligada |
| Segurar OK também liga o mouse | Ligada |
| Azul é o botão direito | Ligada |
| Verde e vermelho trocam a imagem | Ligada |
| Volume e mudo do Windows | Desligada |
| Microfone do controle | Desligada |

O mouse do controle desliga sozinho quando você mexe no mouse de verdade ou deixa o controle parado por 2 minutos.

## O que precisa

- TV LG com **root** e SSH por chave em `~/.ssh/lgtv`. Siga o [passo a passo do root](https://github.com/disnu/tela-lgtv/blob/main/ROOT.md). Não precisa instalar a tela inicial.
- Controle por movimento (Magic Remote).
- Windows 11 com [Windhawk](https://windhawk.net), na mesma rede da TV.
- Para o microfone: [VB-Cable](https://vb-audio.com/Cable/) (gratuito, de terceiros). O PC precisa reiniciar depois.

## Instalar com o Claude

Abra o Claude Code no computador e peça:

> Clone https://github.com/disnu/controle-tv-lg e instale na minha TV LG e neste PC. O IP da TV é (o IP) e o PC está no HDMI (o número).

O Claude lê o [CLAUDE.md](CLAUDE.md), que tem o passo a passo, os cuidados e o que fazer se algo falhar. Ele também pergunta se você quer os projetos irmãos.

## Instalar sem o Claude

1. **Na TV.** Na pasta do projeto, pelo **Prompt de Comando** (não o PowerShell). Troque o `3` no fim pelo HDMI do PC:

   ```bat
   tar cf - tv | ssh -i "%USERPROFILE%\.ssh\lgtv" root@IP_DA_TV "rm -rf /tmp/ctl && mkdir -p /tmp/ctl && cd /tmp/ctl && tar xf - && sh tv/instalar.sh 3"
   ```

2. **No PC.** No Windhawk, crie um mod novo, cole [`controle-tv-lg.wh.cpp`](controle-tv-lg.wh.cpp) e compile. Nos ajustes, ponha o IP da TV e escolha [o que usar](#escolher-o-que-usar).
3. Se quiser os botões verde e vermelho, instale também o [tv-no-hdmi](https://github.com/disnu/tv-no-hdmi).

Fixe o IP da TV no roteador: se ele mudar, o PC não acha mais a TV.

Para desfazer, desative o mod e rode `tv/desfazer.sh` do mesmo jeito.

## O microfone

Com o VB-Cable instalado e a chave do microfone ligada, o microfone padrão do Windows passa a ser o "CABLE Output". O mod leva para ele a voz do seu microfone normal e, enquanto você segura o botão, a do controle no lugar. Assim nenhum aplicativo precisa trocar de microfone. Para trocar o microfone normal, escolha outro no Windows: o mod entende e volta o padrão para o cabo. Com a chave desligada, o mod não toca no som do Windows.

## Leveza e segurança

- No PC, o mod roda dentro do Explorer. Só abre um processo (`ssh`, uns 3 MB) enquanto o mouse ou o microfone do controle está em uso.
- O mod não abre nenhuma porta no PC. A TV escuta na porta 47399 só enquanto a entrada do PC está na tela, **sem senha**: quem estiver na sua rede poderia fazer o controle parar de responder na TV. Movimentos e voz passam pelo SSH, com a chave.

## Projetos irmãos

| Projeto | O que faz |
|---|---|
| [tv-no-hdmi](https://github.com/disnu/tv-no-hdmi) | Botão do Windows que joga a imagem para a TV |
| [tela-lgtv](https://github.com/disnu/tela-lgtv) | Tela inicial minimalista para TV LG, e o passo a passo do root |

## Avisos

- Testado em **uma** TV: 55NANO77SRA, webOS 10.3.2. O caminho do movimento e da voz do controle muda entre versões do webOS.
- Os scripts `instalar.sh` e `desfazer.sh` juntam os passos feitos à mão nessa TV e ainda não foram rodados em outra.
- Projeto pessoal, sem ligação com a LG. Root e mudanças no sistema são por sua conta e risco.
