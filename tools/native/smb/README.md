# SMB Vanilla na Guition S31

O app usa o [SMB-Vanilla](https://github.com/nukep/SMB-Vanilla/tree/ba053e1323e008c03c7bcf7be6411a2bfe98e8e0)
em C, compilado para RV32. O CelerOS carrega o módulo CLRN v2 na PSRAM.
A lógica, os tiles e a geração de áudio rodam no módulo. O JS lê os
controles, desenha as laterais e entrega PCM mono de 44,1 kHz ao sistema.
Do Anemoia são usados o sintetizador Apu2A03 e a paleta. Não há CPU 6502
nem carregador de cartuchos no app.

## Preparar e instalar

Use a [Guition com CLRN habilitado](../../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs).
Nesse perfil experimental, módulos nativos têm acesso privilegiado e toda a
PSRAM cacheável fica executável. Instale apenas código de confiança.

O build precisa de Git, Python 3 com Pillow, Node, toolchain RISC-V do
ESP-IDF 6.2-beta1 e um cartucho pessoal em formato iNES ou ZIP. A opção
`--test` usa também GCC/G++ com AddressSanitizer. Para compilar sem rede,
passe `--source /caminho/SMB-Vanilla` com o commit acima disponível.

```sh
python3 tools/native/smb/build.py "/caminho/cartucho.zip" build-smb-s31/SMBVanilla --gamepad --test
python3 tools/celerctl.py -p /dev/ttyACM0 apps install build-smb-s31/SMBVanilla --sd --run
```

O programa produz a pasta e o ZIP instalável ao lado dela. Os dois
contêm recursos extraídos do cartucho. Mantenha-os locais, fora do
Git e do hub. Os fontes do port e os testes dispensam dados do cartucho
no repositório. A licença do núcleo está no [projeto original](https://github.com/nukep/SMB-Vanilla/blob/ba053e1323e008c03c7bcf7be6411a2bfe98e8e0/LICENSE.md).

## Jogar

- START inicia, pausa e retoma. SELECT escolhe o número de jogadores.
- Use o direcional para mover, A para pular e B para correr ou atirar.
  É possível segurar o direcional e os dois botões ao mesmo tempo.
- SOM liga ou desliga o áudio. SAIR volta ao launcher.
- Com `--gamepad`, permita a entrada no primeiro uso e selecione o controle
  BLE em **Controle BT → Procurar device**. Sem a opção, o toque funciona
  sem a permissão de entrada.

## Compatibilidade e testes

O build reconhece a revisão Europe Rev A e a imagem NTSC de referência
do upstream. A revisão europeia foi testada. O adaptador reposiciona
as tabelas de labirintos, inimigos e música da revisão europeia.
Os gráficos e níveis vêm do cartucho. A física e o ritmo seguem a
implementação NTSC do SMB-Vanilla, cerca de 60,1 passos por segundo.

O teste C verifica movimento, salto, áudio e a inicialização das 32
fases, incluindo quadros sem desenho. O teste JS simula os controles
com e sem `Input.padState` e verifica a liberação do módulo ao sair.
Na placa, confira o log com `python3 tools/celerctl.py logcat --dump`.
O primeiro intervalo de cinco segundos informa passos, quadros desenhados
e aceitação de PCM. A frequência física do painel é independente.
