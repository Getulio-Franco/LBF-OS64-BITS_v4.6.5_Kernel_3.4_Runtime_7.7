# LBF-OS64-BITS_v4.6.5_Kernel_3.4_Runtime_7.7
SISTEMA OPERACIONAL  x86-64 BITS

Foi feita uma alteração e melhorias no arquivo fat32_file e no interrupts.asm

🎮 LBF-OS — Runtime de Jogos, Diagnóstico de Disco e Evolução do Kernel
<p align="center"> <strong>Um sistema operacional em evolução, onde jogos também são ferramentas de engenharia e diagnóstico.</strong> </p>
<p align="center"> <img src="https://img.shields.io/badge/Architecture-x86__64-blue?style=for-the-badge" /> <img src="https://img.shields.io/badge/Kernel-C%20%2B%20Assembly-orange?style=for-the-badge" /> <img src="https://img.shields.io/badge/Filesystem-FAT32-green?style=for-the-badge" /> <img src="https://img.shields.io/badge/Games-6-purple?style=for-the-badge" /> <img src="https://img.shields.io/badge/Status-In%20Development-yellow?style=for-the-badge" /> </p>

📖 Sobre o projeto
O LBF-OS64BITS é um sistema operacional em desenvolvimento que reúne implementação de kernel, gerenciamento de arquivos, aplicações nativas, interface gráfica e ferramentas próprias de diagnóstico.
Esta versão representa um avanço importante em três frentes:
•	🎮 Runtime de jogos: seis jogos funcionais, com renderização direta, física, inteligência artificial, power-ups e recordes persistentes.
•	🔍 ScanDisk v3.5: ferramenta de auditoria lógica do FAT32 e do Runtime_Banco.
•	🔧 Correções profundas no kernel: identificação e resolução de dois bugs reais nas rotinas de interrupção e no driver FAT32.
Mais do que adicionar funcionalidades, esta atualização demonstra uma abordagem importante de engenharia: utilizar aplicações reais para exercitar o sistema e encontrar problemas que testes convencionais não haviam revelado.

📂 Principais novidades
Componente	Novidade
🎮 Runtime de Jogos	Seis jogos completos
🔍 ScanDisk v3.5	Auditoria de arquivos, banco de dados e syscalls
⚙️ Kernel	Correção na passagem do quarto argumento das syscalls
💾 Driver FAT32	Correção de leituras incompletas reportadas como sucesso
🖥️ Terminal v4.8	Correção de leitura e comparação de arquivos
🗄️ Runtime_Banco	Validação estrutural de arquivos .CAT e .TBL

🎮 Runtime de Jogos
O runtime conta com seis títulos independentes, compartilhando uma arquitetura de renderização e gerenciamento de entrada.
Todos utilizam:
•	Janela de 900 × 680 pixels.
•	Arena de jogo de 640 × 560 pixels.
•	Painel lateral de status.
•	Renderização gráfica direta.
•	Sistema de recordes persistentes.
•	Efeitos sonoros sintetizados.
•	Mecânicas próprias de cada jogo.
🕹️ Jogos disponíveis
1. Arkanoid v2.0
•	8 fases desenhadas.
•	Blocos que exigem de 1 a 3 golpes.
•	Blocos indestrutíveis.
•	9 tipos de power-ups.
•	Multibola com até 8 bolas.
•	Canhão laser.
•	Sistema de combos de até ×5.
•	Recorde persistente: ARKANOID.DAT.
2. Space Invaders v2.2
•	8 formações de inimigos.
•	4 tipos de aliens.
•	Sprites de 11 × 8 pixels com 2 frames.
•	Movimento sincronizado com efeitos sonoros.
•	UFO com bônus variável.
•	6 power-ups.
•	Recorde persistente: INVADERS.DAT.
3. Snake v2.0
•	8 mapas procedurais.
•	4 tipos de comida.
•	4 power-ups.
•	Interpolação suave de movimento.
•	Fila de até 2 direções.
•	Cabeça animada com olhos e língua.
•	Recorde persistente: SNAKE.DAT.
4. Tetris v2.2
•	Rotação SRS com Wall Kick.
•	Fila de próximas 5 peças.
•	Sistema HOLD.
•	Ghost Piece.
•	Hard Drop.
•	Lock Delay com reset.
•	DAS/ARR.
•	Sistema de peças Bag de 7.
•	Recorde persistente: TETRIS.DAT.
5. Bomberman v2.0
•	Explosões em cadeia.
•	6 power-ups, incluindo chute, remoto e escudo.
•	4 inteligências artificiais distintas.
•	Porta escondida.
•	Movimento contínuo.
•	Corner Assist.
•	Recorde persistente: BOMBER.DAT.
6. Top Gear v1.1
•	Motor gráfico pseudo-3D.
•	Curvas e elevações de pista.
•	8 pistas temáticas.
•	5 carros rivais.
•	Sistema de nitro.
•	4 marchas.
•	Acelerador com estado persistente (Latch).
•	Recorde persistente: TOPGEAR.DAT.

🏎️ Engenharia gráfica: motor pseudo-3D do Top Gear
O Top Gear utiliza um motor de renderização pseudo-3D baseado em segmentos de pista.
A pista é representada por um array de 1.600 segmentos, cada um contendo informações de curva e altura.
A cada frame, o motor executa:
1.	Projeção dos 110 segmentos à frente do jogador.
2.	Cálculo da escala utilizando CAM_DEPTH / distância.
3.	Acumulação das curvas para produzir o efeito de perspectiva.
4.	Renderização de trás para frente.
5.	Desenho da pista utilizando trapézios preenchidos linha por linha.
O carro permanece visualmente fixo na parte inferior da tela, enquanto o cenário se movimenta.
A física também considera a força centrífuga: nas curvas, o veículo tende a ser empurrado para fora da pista, exigindo correção do jogador.
👾 Engenharia sonora: Space Invaders
O movimento dos aliens é sincronizado com a trilha sonora.
Cada passo da formação reproduz um dos quatro tons graves em sequência.
A velocidade aumenta progressivamente conforme a quantidade de inimigos diminui:
•	Intervalo inicial: 34 frames.
•	Intervalo mínimo: 3 frames.
Isso reproduz a aceleração característica do arcade original, mantendo movimento e áudio sincronizados.

📐 Arquitetura de Renderização
Durante o desenvolvimento dos jogos, foram identificadas quatro regras fundamentais para qualquer aplicação que desenhe diretamente na área gráfica.
Essas regras são importantes para evitar problemas de renderização no SDK do LBF-OS.
Regra 1 — Desenhar fundos em faixas
Retângulos muito grandes podem não aparecer corretamente na tela.
Foi observado experimentalmente que um retângulo de 100 × 60 pixels era exibido, enquanto um de 640 × 560 pixels não apresentava o resultado esperado.
Evite:
c
graphics_fill_rect(GX, GY, GW, GH, cor);
Utilize:
c
for (int i = 0; i < 8; i++) {
    int fh = GH / 8;
    int fy = GY + i * fh;

    if (i == 7)
        fh = GH - 7 * (GH / 8);

    graphics_fill_rect(
        GX,
        fy,
        GW,
        fh,
        base + i * passo
    );
}
A divisão em oito faixas permite construir o fundo de maneira mais confiável.
Regra 2 — Nunca pintar a janela inteira
Não utilize:
c
graphics_fill_rect(0, 0, WIN_W, WIN_H, cor);
Essa operação pode apagar a barra de título e o botão [X], impedindo que o usuário feche a janela normalmente.
O correto é desenhar somente dentro da área da aplicação:
c
graphics_fill_rect(GX, GY, GW, GH, cor);
A moldura da janela deve continuar sob responsabilidade de gui_draw_form.
Regra 3 — graphics_draw_rect também preenche
Foi identificado que, na implementação atual do SDK, as duas funções executam a mesma syscall:
c
void graphics_draw_rect(...) {
    sys_draw_rect(...);
}

void graphics_fill_rect(...) {
    sys_draw_rect(...);
}
Portanto, graphics_draw_rect não funciona como uma borda vazada.
Utilizá-la para desenhar contornos pode cobrir completamente o conteúdo interno.
Solução: implementar um helper Borda() utilizando quatro retângulos finos:
c
void Borda(int x, int y, int w, int h, int cor) {
    graphics_fill_rect(x, y, w, 1, cor);
    graphics_fill_rect(x, y + h - 1, w, 1, cor);
    graphics_fill_rect(x, y, 1, h, cor);
    graphics_fill_rect(x + w - 1, y, 1, h, cor);
}
Essa abordagem deve ser utilizada em molduras, caixas, painéis e contornos.
Regra 4 — Respeitar a ordem do Flush
Os testes confirmaram que, após Render_Game, não existe outra etapa sobrescrevendo o desenho.
Se algum elemento não aparece, a investigação deve começar dentro da própria rotina de renderização.
Um retângulo magenta de teste pode ajudar a identificar se o caminho gráfico está funcionando.

⌨️ Sistema de entrada: Latch
O driver de teclado não garante repetição contínua das teclas pressionadas.
Uma implementação baseada em contadores que diminuem a cada frame pode interromper uma ação enquanto o usuário continua segurando a tecla.
Esse comportamento foi observado no acelerador do Top Gear e no movimento do Snake e do Bomberman.
A solução é utilizar um estado persistente, chamado Latch.
Exemplo:
c
if (k == 'w') {
    acel_ligado = true;
    freando = false;
}

if (k == 's') {
    freando = true;
    acel_ligado = false;
}
A ação permanece ativa até que outra entrada altere seu estado.
O painel também apresenta informações como:
text
ACELERADOR: LIGADO
FREIO: DESLIGADO
Isso permite que o jogador compreenda o estado atual dos controles.

🔍 ScanDisk v3.5
O ScanDisk é uma ferramenta de diagnóstico lógico desenvolvida para examinar o sistema de arquivos FAT32 e verificar a integridade estrutural do Runtime_Banco.
Seu objetivo é identificar inconsistências, falhas de leitura, problemas de escrita e divergências entre diferentes operações do sistema.
Etapas de diagnóstico
Etapa	Verificações
INVENTÁRIO	Entradas de diretório, nomes duplicados e atributos estranhos
LEITURA	Determinismo, duas leituras iguais e fatias read_at com clamp
BANCOS	Magic, headers, descritores, flags, PK duplicada e next_pk
ÓRFÃOS	.TBL sem .CAT, .CAT sem tabela e resíduos .TMP/.OLD
DRIVER	Comparação entre read_at e read no mesmo arquivo
ESCRITA	Teste de round-trip com nove operações
Teste de escrita
O ScanDisk executa uma sequência de nove operações:
1.	Write.
2.	Read_at.
3.	Append.
4.	Write_at.
5.	Copy.
6.	Rename.
7.	Remove.
8.	Make Directory.
9.	Limpeza dos arquivos temporários.
O objetivo é verificar a coerência das operações de arquivo e identificar falhas que poderiam passar despercebidas em testes isolados.
Otimizações implementadas
Cache de leitura
Anteriormente, Read_File relia o arquivo inteiro a cada solicitação de uma fatia.
Um arquivo ELF de 150 KB poderia gerar aproximadamente 80 leituras completas, totalizando cerca de 12 MB de I/O por arquivo.
Agora, o arquivo é carregado uma única vez e as operações seguintes utilizam os dados em RAM.
Exame incremental
O diagnóstico anteriormente era executado de maneira bloqueante dentro do callback do botão.
O laço while(1) impedia o processamento normal do mouse e congelava o Explorer durante a operação.
A solução foi implementar uma máquina de estados:
•	Um arquivo é examinado por ciclo.
•	A interface pode ser redesenhada entre as etapas.
•	O sistema executa sys_sleep.
•	O mouse continua respondendo.
•	A barra de progresso acompanha o diagnóstico real.
Limitação técnica
O ScanDisk realiza uma auditoria lógica, não uma inspeção direta da FAT bruta.
Atualmente, ele não consegue identificar diretamente:
•	Clusters órfãos.
•	Cross-links.
•	Inconsistências internas da tabela FAT em nível de cluster.
Essas funcionalidades dependem da futura implementação e exposição das syscalls SYS_FATINFO e SYS_FATMAP.
Essa limitação é informada explicitamente no laudo do diagnóstico.

🐛 Correções profundas no Kernel
Uma das partes mais importantes desta versão foi a identificação e correção de dois problemas reais na camada de baixo nível do sistema.
1. Correção na passagem do quarto argumento das syscalls
Durante os testes do ScanDisk, foi identificada uma divergência:
•	O ScanDisk apontava MAGIC corrompido em sete bytes.
•	A Agenda conseguia ler os mesmos arquivos normalmente.
•	O Backup verificava os arquivos como IDENTICO.
Os dados estavam intactos. O problema estava na passagem dos argumentos entre o userland e o handler de interrupção.
Causa raiz
O _do_syscall coloca o quarto argumento em R10, mas o handler da interrupção estava lendo o valor de RCX.
Código incorreto:
asm
; ERRADO
; RCX continha o terceiro argumento, não o quarto.

mov r8, [rsp + 96]
Código corrigido:
asm
; CORRETO
; O quarto argumento está em R10.

mov r8, [rsp + 40]
Syscalls afetadas
Syscall	Consequência
SYS_FATREADAT	Recebia o tamanho no lugar do offset
SYS_FATWRITEAT	Escrita em posição incorreta
Futuras syscalls com 4 argumentos	Também estariam sujeitas ao mesmo problema
Isso explica por que sys_fat_read, com três argumentos, funcionava corretamente, enquanto read_at, com quatro argumentos, apresentava resultados incorretos.
Mapa de offsets após PUSH_ALL
Referência da organização da pilha após os 15 pushes:
Registrador	Offset	Registrador	Offset
R15	0	RBP	64
R14	8	RDI	72
R13	16	RSI	80
R12	24	RDX	88
R11	32	RCX	96
R10	40	RBX	104
R9	48	RAX	112
R8	56		
Essa referência deve ser preservada para futuras alterações no handler de interrupção.
2. Correção de sucesso falso no driver FAT32
Arquivo afetado:
text
fat32_file.c
Na função fat32_read_file_at_offset, quando a cadeia de clusters terminava antes da quantidade solicitada, o laço encerrava com:
c
total_read < size
Mesmo assim, a função retornava:
c
FS_SUCCESS
O restante do buffer permanecia sem preenchimento, causando resultados inconsistentes.
Alterações implementadas
Correção	Risco	Resultado
read_at exige total_read == size	Baixo	Elimina sucesso falso
Remoção de K_TRY/K_EXCEPT	Baixo	Evita spin_unlock sem lock
kfree em todos os caminhos de erro	Baixo	Evita vazamento de temp_c
Reserva do cluster na FAT antes da gravação	Médio	Fecha janela de inconsistência
Detecção de EOC prematuro e loops na FAT	Baixo	Erros explícitos
Arquivo vazio retorna sucesso com 0 bytes	Baixo	Semântica correta
Atenção ao header fat32_file.h
O header continha uma declaração inadequada:
c
static void fat32_zero_cluster(uint32_t c);
Funções static não devem ser declaradas dessa maneira em um header compartilhado.
Além disso, a assinatura foi alterada para:
c
int fat32_zero_cluster(uint32_t c);
O retorno agora permite indicar sucesso ou falha, necessário para a lógica de rollback.
Remova a declaração antiga do header antes de compilar.

🗄️ Runtime_Banco
O Runtime_Banco também recebeu uma camada de verificação estrutural integrada ao ScanDisk.
O sistema trabalha com dois arquivos principais:
•	.CAT: catálogo e metadados da tabela.
•	.TBL: armazenamento dos registros.
Verificações estruturais
Verificação	Objetivo
LBFCAT1	Validar o Magic do catálogo
LBFTBL1	Validar o Magic da tabela
num_campos	Conferir os descritores reais
rec_size	Comparar com a soma dos campos
num_regs	Validar a capacidade calculada
next_pk	Detectar risco de repetição de chave primária
Flags de registro	Identificar estados inválidos
PK duplicada	Encontrar conflitos de chave
PK autoincrement zerada	Identificar inconsistências
Encaminhamento de problemas
O diagnóstico também indica qual ferramenta deve ser utilizada conforme o problema encontrado:
Problema	Ferramenta indicada
Corrupção estrutural	recover.elf
Tabela órfã	studio.elf
Perda de dados	beckup.elf

🖥️ Terminal v4.8
O comando chk recebeu uma correção no cálculo do tamanho das leituras.
Anteriormente, o terminal solicitava sempre 64 bytes a partir de size / 2, podendo ultrapassar o final do arquivo.
Isso gerava falsos resultados de DIVERGENTE em arquivos íntegros entre 65 e 127 bytes.
Correção implementada
O tamanho solicitado agora respeita o limite disponível:
c
len = min(64, size - off);
Também foram implementadas:
•	Inicialização dos buffers antes das leituras.
•	Identificação do offset exato da primeira diferença.
•	Testes de fatias em arquivos pequenos.
•	Remoção da condição que ignorava arquivos com size <= 64.
Essas mudanças tornam o diagnóstico de integridade mais confiável.

🛠️ Compilação e cuidados de desenvolvimento
Antes de compilar esta versão do kernel, confira os seguintes pontos.
Correções obrigatórias
•	Remover static void fat32_zero_cluster(uint32_t c); de fat32_file.h.
•	Confirmar que fat32_zero_cluster possui assinatura de retorno int.
•	Confirmar que interrupts.asm contém mov r8, [rsp + 40] no syscall_int_handler.
•	Conferir os caminhos de liberação de memória em fat32_file.c.
Ao desenvolver novos jogos e aplicações gráficas
•	Dividir fundos grandes em faixas.
•	Nunca pintar a janela inteira.
•	Não utilizar graphics_draw_rect como borda.
•	Utilizar o helper Borda().
•	Respeitar a ordem de renderização e flush.
•	Utilizar Latch para ações de teclas pressionadas.
•	Manter o movimento constante por frame, sem depender diretamente da velocidade de processamento.
Diagnóstico de problemas gráficos
Se algum elemento não aparecer na tela, siga esta sequência:
1.	Desenhe um retângulo magenta de 100 × 60 pixels no final do render.
2.	Se aparecer, verifique se o fundo está sendo desenhado com um único retângulo grande.
3.	Confira se existe alguma operação desenhando em (0, 0, WIN_W, WIN_H).
4.	Verifique se graphics_draw_rect está sendo utilizado incorretamente como borda.
Não comece alterando cores, transparência ou color key: esses caminhos já foram investigados durante o desenvolvimento.

🔮 Próximos passos
O desenvolvimento do LBF-OS continua com as seguintes prioridades:
•	Implementar SYS_FATINFO e SYS_FATMAP para auditoria da FAT bruta.
•	Aplicar o sistema Latch no Snake e Bomberman.
•	Desenvolver um Launcher de jogos com leitura dos recordes.
•	Atualizar recover.elf para a convenção corrigida de read_at.
•	Implementar suporte EHCI/USB para armazenamento externo.

🧪 Filosofia de desenvolvimento
O LBF-OS segue uma abordagem de desenvolvimento em que cada nova aplicação também serve como instrumento de validação do sistema operacional.
Os jogos não são apenas demonstrações gráficas: eles exercitam teclado, temporização, renderização, arquivos, áudio, memória e syscalls.
O ScanDisk não é apenas uma ferramenta de manutenção: ele também testa a coerência entre diferentes camadas do kernel.
Foi justamente essa integração que permitiu descobrir um erro na passagem de argumentos das syscalls e uma falha de integridade no driver FAT32.
Construir aplicações reais, encontrar problemas reais e corrigir a infraestrutura que as sustenta.
Essa é a proposta desta versão do LBF-OS.

🤝 Contribuição
Contribuições, testes, sugestões e melhorias são bem-vindos!
Você pode:
•	Clonar o repositório.
•	Testar os jogos e aplicações.
•	Investigar problemas no kernel.
•	Melhorar o runtime gráfico.
•	Desenvolver novas ferramentas.
•	Criar novos jogos para o sistema.
•	Contribuir com documentação e correções.
Se encontrar algum problema, abra uma Issue com a descrição do comportamento observado e, se possível, os passos para reproduzi-lo.

<p align="center"> <strong>🎮 LBF-OS64BITS</strong> <br /> <em>Um sistema operacional construído na prática, camada por camada.</em> <br /><br /> <strong>Kernel • Graphics • FAT32 • Runtime • Games • Diagnostics</strong> </p>
