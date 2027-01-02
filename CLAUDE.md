# Guia para o Claude: controle da TV LG no PC

Fale com a pessoa na língua dela, em termos simples. Ela pode não ser técnica. Faça você o que der e deixe para ela só o que precisa das mãos dela.

## Comece perguntando

Diga em uma frase o que este projeto faz: o controle da TV LG vira mouse e microfone do PC. Depois pergunte, em uma mensagem só:

1. O IP da TV e em qual HDMI o PC está ligado.
2. A TV já tem root? Sem root, siga o [ROOT.md do tela-lgtv](https://github.com/disnu/tela-lgtv/blob/main/ROOT.md) antes. Nunca peça senha no chat: use a chave `~/.ssh/lgtv`.
3. Quais funções quer? Cada uma tem uma chave nos ajustes: **mouse** (com "segurar OK" e "azul é o botão direito"), **verde e vermelho** trocam a imagem, **volume** do Windows e **microfone**. As duas últimas vêm desligadas. O microfone precisa do VB-Cable, um driver de terceiros que pede para reiniciar e muda o microfone padrão do Windows. Só baixe com um sim, da página oficial (vb-audio.com). Sem ele, o resto funciona.
4. Quer também os projetos irmãos? Explique cada um em uma linha:
   - **[tv-no-hdmi](https://github.com/disnu/tv-no-hdmi)**: botão no Windows que joga a imagem para a TV. **Recomende**: sem ele, os botões verde e vermelho não fazem nada.
   - **[tela-lgtv](https://github.com/disnu/tela-lgtv)**: tela inicial limpa, sem anúncios, com YouTube sem anúncios e Nuvio. Como a TV já vai ter root, é um bom momento.

Se quiser mais de um, instale nesta ordem, terminando e testando cada um antes do próximo:

1. root na TV ([ROOT.md](https://github.com/disnu/tela-lgtv/blob/main/ROOT.md)), se for usar a tela ou o controle;
2. [tela-lgtv](https://github.com/disnu/tela-lgtv);
3. [tv-no-hdmi](https://github.com/disnu/tv-no-hdmi);
4. [controle-tv-lg](https://github.com/disnu/controle-tv-lg).

Clone cada projeto na própria pasta e siga o CLAUDE.md dele. Reaproveite o que a pessoa já respondeu (IP da TV, chave SSH, número do HDMI, nome da TV). Um "não" para um projeto encerra o assunto: não ofereça de novo.

## Instalar na TV

```sh
tar cf - tv | ssh -i ~/.ssh/lgtv root@IP 'rm -rf /tmp/ctl && mkdir -p /tmp/ctl && cd /tmp/ctl && tar xf - && sh tv/instalar.sh HDMI'
```

Rode em Bash ou no Prompt de Comando: o PowerShell 5 estraga o arquivo no `|`. A primeira conexão SSH precisa ter sido aceita antes, porque o mod usa `BatchMode` e não responde perguntas. Se não foi, peça para a pessoa rodar uma vez `ssh -i "%USERPROFILE%\.ssh\lgtv" root@IP` no Prompt de Comando e responder `yes`.

## Instalar no PC

O Windhawk não tem instalação por comando: a pessoa faz a parte da janela, e você guia um passo por vez.

1. Veja se já existe: `Test-Path "$env:ProgramFiles\Windhawk\windhawk.exe"`. Se não, explique o que é e peça um sim para instalar: `winget install --id RamenSoftware.Windhawk -e`. O Windows pede a permissão de administrador; quem aceita é a pessoa.
2. Copie o código para a área de transferência, na pasta do projeto (avise que isso substitui o que estiver copiado):

   ```powershell
   Get-Content -Raw -Encoding UTF8 controle-tv-lg.wh.cpp | Set-Clipboard
   ```

   Sem o `-Encoding UTF8`, os acentos estragam.
3. Peça para a pessoa: abrir o Windhawk, clicar em **Create a New Mod**, clicar no código de exemplo, Ctrl+A, Ctrl+V, **Compile Mod** e depois **Exit Editing Mode**. O mod deve aparecer ligado na lista.
4. Os ajustes ficam na aba **Settings** do mod. Depois de mudar, é preciso salvar.
5. O nome da TV vem de Configurações > Tela, ou deste comando, com a TV ligada e o cabo no lugar:

   ```powershell
   Get-CimInstance -Namespace root\wmi -ClassName WmiMonitorID | ForEach-Object { if ($_.UserFriendlyName) { -join [char[]]($_.UserFriendlyName -ne 0) } }
   ```

Para confirmar que carregou: `(Get-Process explorer).Modules.ModuleName | Where-Object { $_ -like 'local@*' }`.

Para atualizar, a pessoa abre o mod que já tem, edita, cola o código novo e compila. Não crie um segundo mod igual: os dois brigariam.

Nos ajustes deste mod, preencha o **IP da TV** e o começo do nome dela, e ligue só as funções que a pessoa escolheu. Mudar uma chave depois não exige nada na TV. Ao atualizar de uma versão antes da 1.2, atualize também o programa da TV, e avise que volume e microfone vêm desligados.

## Testar

Com a TV na entrada do PC, confira `netstat -ltn | grep 47399` na TV e, no PC, `Get-NetTCPConnection -RemotePort 47399`, que deve dizer `Established`. Depois peça para a pessoa testar, um por vez: verde, amarelo, clique, azul, volume, microfone e vermelho, só os que ela ligou. Não mande teclas nem troque de entrada se ela estiver assistindo algo.

## Se algo falhar

Vá por camadas e pare na primeira que falhar:

1. **A TV está escutando?** Sem a porta 47399, com a TV na entrada do PC: o `ENTRADA=` em `/var/lib/webosbrew/init.d/controle-pc` está certo? `getForegroundAppInfo` deve dizer `com.webos.app.hdmi` e o número. Rode `python3 -S /tmp/controle-pc.py` à mão para ver o erro.
2. **O PC conecta?** Se não: IP certo no ajuste? Mesma rede? O IP mudou?
3. **A imagem está só na TV?** Mouse e microfone não ligam com os monitores acesos.
4. **O SSH abre sem perguntar nada?** `ssh -o BatchMode=yes -i ~/.ssh/lgtv root@IP id`.
5. **As teclas chegam?** Os códigos deste modelo: vermelho 398, verde 399, amarelo 400, azul 401, microfone 428, mudo 113, volume 114 e 115. Outro controle pode usar outros.

| Sintoma | Causa provável |
|---|---|
| Uma função não responde e o botão faz o que é da TV | A chave dela está desligada nos ajustes do mod |
| Só verde e vermelho não funcionam | Falta o mod tv-no-hdmi, ou ele está desligado |
| Amarelo mostra o aviso, mas o ponteiro não anda | O serviço `mrcu` desta versão do webOS é diferente |
| O aviso do microfone aparece, mas ninguém ouve | Falta o VB-Cable ou reiniciar o PC. O microfone do aplicativo deve ser o "CABLE Output" ou o padrão |
| A voz não chega nem com o VB-Cable | O `hidraw` ou o formato da voz é outro neste modelo. Compare com o que está em "O que já aprendemos" |
| O microfone normal parou | Escolha-o de novo nas configurações de som do Windows: o mod passa a usá-lo como fonte |

Em outro modelo de TV, investigue só lendo (`/proc/bus/input/devices`, `/dev/hidraw*`) antes de mudar algo, e diga à pessoa que é território novo. Medir a voz não exige gravar: não salve áudio sem ela pedir. Se corrigir algo, mude só na cópia dela e conte o que mudou.

Para desfazer: desative o mod no Windhawk e rode `sh tv/desfazer.sh` na TV.

## Como funciona

- O PC conecta na TV (TCP 47399) e diz a cada 3 s `OP <letras>` com as funções ligadas (`c` cores, `m` mouse, `o` segurar OK, `a` azul, `v` volume, `f` microfone), e `ON <minutos>`, `OFF` ou `SAI` (mexeram no mouse de verdade). Sem notícia por 12 s, a TV toma o controle de volta.
- A TV manda uma letra: `V` verde, `R` vermelho, `M` abrir a ligação do mouse, `+`, `-` e `0` volume e mudo do Windows. Só com o `M` o mod abre `ssh ... cat /tmp/mouse-pc`.
- Nesse canal vão eventos de 16 bytes (`<IIHHi`), como os do Linux de 32 bits. Tipos próprios: `0xF0` mouse ligou ou desligou, `0xF1` 480 bytes de voz (16 kHz, mono, 16 bits), `0xF2` microfone ligou ou desligou.
- `V` e `R` viram a mensagem `TvNoHdmi.Trocar` para a janela `TvNoHdmi`, do outro mod.

## O que já aprendemos (webOS 10.3.2)

- `event3` é o controle. O programa o segura com `EVIOCGRAB` e devolve à TV, por outro `event`, o que não é do PC.
- A TV só lê o movimento com a seta dela na tela, então pedimos direto a `com.webos.service.mrcu`.
- A voz vem do `hidraw0`, relatório `0xfe`: dois quadros mSBC de 57 bytes, nas posições 6 e 66, decodificados com a `libsbc` da TV. Sem `restartTimer` a cada 4 s, a TV corta em 10 s.
- Enquanto fala, o controle **não manda movimento**. É limite dele: por isso o mouse desliga.
- `luna-send` sem `</dev/null` trava em SSH ou script. Use também `timeout`.
- As respostas do serviço de voz trazem chaves da TV: não mostre nem guarde.
