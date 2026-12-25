# Chunk Alert

**Um aviso na tela para quando você esquece a render distance do Minecraft Java alta demais.** Passou de 16 chunks, aparece um gráfico subindo, como uma ação em alta. Voltou para 16 ou menos, ele some.

![Aviso no topo da tela do Minecraft: gráfico laranja subindo, 24 chunks, +120%, Reduza para 16](docs/imagens/alerta.png)

*Imagem de demonstração, feita em ambiente de teste.*

É um programa para Windows, separado do jogo. **Não é mod:** não precisa de Fabric, Forge nem NeoForge.

## Para que serve

A **render distance** (distância de renderização) é até onde o jogo mostra o mundo, contada em **chunks**, blocos de terreno de 16 × 16. O problema é que o peso não cresce em linha reta: o jogo carrega um quadrado em volta de você, então aumentar um pouco a distância aumenta muito a área.

| Render distance | Chunks em volta de você | Área a mais que em 16 |
|---:|---:|---:|
| 12 | 625 | menor |
| **16** | **1.089** | **limite do aviso** |
| 24 | 2.401 | +120% |
| 32 | 4.225 | +288% |

É fácil subir esse valor para ver uma paisagem, esquecer e depois estranhar o jogo travando. No multiplayer isso pode pesar mais, pois há mais jogadores e construções por perto; por isso o aviso online fica **vermelho**. O servidor também pode limitar a distância: o aviso usa o valor que **você** configurou.

## Intenções do projeto

**O que ele faz:** lembra você de baixar a render distance. Só isso.

**O que ele não faz:**

- **Não muda o jogo** nem as suas configurações. Quem decide baixar o valor é você.
- **Não dá vantagem** sobre outros jogadores e não automatiza nada.
- **Não mede FPS** nem promete aumentar o desempenho. O +120% é o aumento da área, não a perda de FPS.
- **Não usa a internet**, não coleta dados e não pede administrador.

## Começar

**Precisa de:** Windows 10 ou 11 de 64 bits e Minecraft **Java** oficial, pelo Minecraft Launcher. Não funciona com o Bedrock.

1. Baixe o **`ChunkAlert.exe`** na [página de versões](https://github.com/DuduSchu/Chunk-Alert-Minecraft/releases/latest) e abra.
   - O Windows pode mostrar um aviso azul, porque o programa não tem assinatura digital paga. Se quiser continuar, clique em **Mais informações > Executar assim mesmo**.
2. Clique no **ícone do gráfico laranja**, perto do relógio do Windows, e escolha **Criar atalho "Minecraft + Alerta"**.
3. Abra o jogo sempre por esse atalho, que fica na Área de Trabalho. Ele abre o alerta e o launcher juntos.

Depois disso, pode apagar o arquivo baixado: o atalho usa uma cópia própria do programa.

**Para testar:** no jogo, ponha 17 chunks ou mais e **saia da tela de configurações**. É nessa hora que o Minecraft salva o valor.

## Como ler o aviso

| Na tela | Significa |
|---|---|
| **24 chunks** | A render distance que está configurada |
| **+120%** | Quanto a área carregada é maior do que no limite |
| **Reduza para 16** | O valor sugerido |
| **Laranja** | Um jogador |
| **Vermelho**, "Online: use até 16" | Multiplayer |

O aviso não tira o foco do jogo, e os cliques passam por ele.

## Ajustar

Clique no ícone laranja, perto do relógio:

- **Posição:** 7 lugares. O padrão é o topo, no centro, para não cobrir o F3. Ali ele pode cobrir a barra de vida dos chefes; se incomodar, use **Meio, direita**.
- **Transparência e opacidade:** de 0% a 50% de transparência. O padrão é 30% (70% opaco).
- **Restaurar padrão:** volta aos dois valores acima.
- **Sair:** fecha o alerta.

Ao mudar um ajuste, um exemplo aparece por 4 segundos. As escolhas ficam salvas.

### Mudar o limite de 16 chunks

Clique com o botão direito no atalho **Minecraft + Alerta**, abra **Propriedades** e, no fim do campo **Destino**, acrescente o limite:

```text
--jogar --limite 12
```

O `--jogar` já estará lá. Se o seu jogo usa outra pasta, acrescente também `--options "D:\pasta\options.txt"`. Ao atualizar o programa, o atalho é refeito e esse ajuste precisa ser colocado de novo.

## Quando ele fecha

- **Cerca de 10 segundos** depois que o jogo e o launcher forem fechados. Se um dos dois continuar aberto, o alerta continua.
- **Depois de 10 minutos**, se o Minecraft não abrir.

Nada fica na bandeja depois de jogar.

## Se algo não funcionar

| Problema | O que fazer |
|---|---|
| O aviso não aparece | Saia da tela de configurações do jogo, para ele salvar o valor |
| Ainda não aparece | Em Gráficos, desligue **Tela cheia exclusiva** |
| O jogo tem mods | O aviso ignora o Minecraft modificado, que mostra `Minecraft*` no título da janela |
| O ícone diz "options.txt não encontrado" | O jogo usa outra pasta: veja [Mudar o limite](#mudar-o-limite-de-16-chunks) |
| O launcher não abre pelo atalho | Abra por ele mesmo: o alerta já está ligado. Depois, [conte o que aconteceu](https://github.com/DuduSchu/Chunk-Alert-Minecraft/issues) |
| Jogando online, continua laranja | A cor vermelha só é reconhecida com o jogo em português, inglês e outros idiomas em que o título diz "Multi..." |

## Como funciona e o que ele acessa

Uma vez por segundo, o programa confere se o arquivo de configurações do jogo mudou, lê a linha `renderDistance` e, se passar do limite, desenha o aviso por cima da janela do Minecraft.

| Acesso | Para quê |
|---|---|
| **Lê** `%APPDATA%\.minecraft\options.txt` | Saber a render distance |
| **Lê** o título das janelas e o caminho dos programas abertos | Saber se o Minecraft está aberto e se é multiplayer |
| **Grava** em `%LOCALAPPDATA%\ChunkAlert` | Guardar a cópia que o atalho usa |
| **Grava** no registro, em `HKEY_CURRENT_USER\Software\ChunkAlert` | Lembrar a posição e a transparência |
| **Cria** o atalho na Área de Trabalho | Só quando você pede |

Nada disso sai do seu computador, e o [código-fonte](codigo-fonte/ChunkAlert.cpp) está aqui para quem quiser conferir.

## Atualizar

Baixe o `ChunkAlert.exe` novo e abra uma vez. Ele fecha a versão antiga e atualiza o atalho que já existe.

## Remover

1. No ícone laranja, clique em **Sair**.
2. Apague o atalho **Minecraft + Alerta** e a pasta `%LOCALAPPDATA%\ChunkAlert`.
3. Opcional: para apagar também os ajustes salvos, abra o PowerShell e rode:

```powershell
# Apaga só os ajustes do Chunk Alert
Remove-Item "HKCU:\Software\ChunkAlert"
```

## O que já foi testado

- **Automático, a cada mudança no código:** o GitHub abre o programa em um Windows de verdade, com uma janela que imita o jogo. Confere se o aviso aparece com 17 e 24 chunks, some com 16, não tira o foco e fecha sozinho.
- **No uso real:** o atalho **Minecraft + Alerta** abre o launcher da Microsoft Store.

Feito para o Minecraft Java 26.4.1. Como não depende de mod loader, deve continuar valendo em outras versões enquanto o jogo guardar `renderDistance` no `options.txt`.

## Para quem quer mexer no código

O programa é um único arquivo em C++, sem bibliotecas extras: [`codigo-fonte/ChunkAlert.cpp`](codigo-fonte/ChunkAlert.cpp). Para compilar no Linux ou no WSL (Ubuntu):

```bash
sudo apt install g++-mingw-w64-x86-64   # instala o compilador para Windows
cd codigo-fonte && ./compilar.sh        # cria o ChunkAlert.exe
```

Para lançar uma versão, aumente o número em [`VERSAO`](VERSAO). Quando a mudança chega ao `main`, o GitHub compila, testa e publica o `.exe` sozinho.

## Licença

O projeto não tem licença aberta: os direitos são reservados ao autor. O código está aqui para consulta, e reutilizar ou redistribuir depende de autorização.

## Créditos

Ideia e direção de [DuduSchu](https://github.com/DuduSchu). Código escrito com ajuda do Claude, da Anthropic.

Projeto independente, sem ligação com a Mojang ou a Microsoft. Minecraft é marca da Mojang.
