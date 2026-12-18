# 🛸 Loucuras

**5 modos malucos para o GTA VI: OVNI, lança-chamas, C4 instantâneo, raio de abdução e chuva de meteoros.**

Addon do **[Buzzacaro Menu](https://github.com/Buzzacar0/buzzacaro-menu)** para GTA VI (Xbox 1.0.2.1 no PC). Feito pelo **Buzzacaro** para os vídeos do canal.

[![Baixar](https://img.shields.io/github/v/release/Buzzacar0/loucuras?label=baixar&style=for-the-badge)](../../releases/latest)

> Não inclui nenhum arquivo do jogo. GTA VI é marca da Take-Two Interactive; este projeto não tem ligação com a Rockstar Games.

## O que faz

1. **Pilotar OVNI**: o disco voador do próprio jogo preso num helicóptero invisível; pilota igual helicóptero, com bombardeio de raios opcional.
2. **Lança-chamas**: atire com qualquer arma e sai fogo na direção da mira (6 a 40 m).
3. **C4 instantâneo**: onde o tiro pega, explode na hora (C4, dinamite gigante, raio, fogos, caminhão-tanque, avião caindo, granada, molotov), de 0,5x a 5x. Nunca explode colado em você.
4. **Raio de abdução**: atire em pessoas ou carros e eles sobem para o céu (e podem explodir em fogos lá em cima).
5. **Chuva de meteoros**: meteoros, tempestade de raios ou apocalipse em volta de você (nunca a menos de 15 m).

## Teclas e menu

Tudo pelo menu **F4 > Addons > Loucuras**. Cada modo tem as suas opções (modelo e altura do disco, alcance do fogo, tipo e tamanho da explosão, área e intervalo dos meteoros). **Desligar Tudo** desliga tudo e some com o OVNI.

## Requisitos

- GTA VI no PC, build **Xbox 1.0.2.1**, rodando no [Vodka](https://github.com/skuza-oss/vodka)
- [ViceHook](https://github.com/0x000NULL/vicehook) (`ViceHook.dll` na pasta `mods`)
- **[Buzzacaro Menu](https://github.com/Buzzacar0/buzzacaro-menu)** (o `Kerosene.asi` na pasta `mods`): o addon aparece dentro dele

## Instalação

1. Baixe o zip em [Releases](../../releases/latest).
2. Copie `Loucuras.asi` para a pasta `mods` do jogo, ao lado do `Kerosene.asi` (Buzzacaro Menu).
3. Abra o jogo (ou aperte **Insert** com ele aberto para recarregar). No jogo: **F4 > Addons**.


## Compilar

Precisa do Visual Studio 2022 (ou Build Tools) com **Desenvolvimento para desktop com C++**. Dê dois cliques em `build.bat`: sai `Loucuras.asi` na mesma pasta. O SDK do ViceHook já vem em `vicehook/`.

## Créditos

- Tipos de explosão: [DurtyFree/gta-vi-data-dumps](https://github.com/DurtyFree) (`explosions.json`, 1.0.2.1).
- [ViceHook](https://github.com/0x000NULL/vicehook), de Ethan Aldrich (MIT): o SDK em `vicehook/` mantém a licença e o aviso dele; os nomes dos natives vêm do NativeDB do [ScriptHook VI](https://github.com/modpapi/scripthook-vi) (CC BY 4.0, `vicehook/LICENSE-nativedb`).
- [Kerosene](https://github.com/ACDevkit/Kerosene), de ACDevkit e colaboradores (MIT): a API de addons (`kerosene_addon.h`, `LICENSE-Kerosene.txt`), base do Buzzacaro Menu.

## Licença

MIT. Veja `LICENSE`.
