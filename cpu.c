#include "cpu_common.h"

/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);

    cpu->rA=cpu->rB=RNONE; 
    cpu->valC=0; cpu->valP=cpu->pc+1;

    if (cpu->icode==I_HALT) { cpu->stat=HLT; return ; }
    if (cpu->icode>I_POPQ) { cpu->stat=INS; return ; }

    int len=0,reg=0,C=0;
    switch (cpu->icode)
    {
        case I_NOP: case I_RET:
            len=1;
            break;
        case I_RRMOVQ: case I_ALU: case I_PUSHQ: case I_POPQ:
            len=2; reg=1; 
            break;
        case I_IRMOVQ: case I_RMMOVQ: case I_MRMOVQ:
            len=10; reg=1; C=2;
            break;
        case I_JMP: case I_CALL:
            len=9; C=1; 
            break;
        default:
            cpu->stat = INS;
            return;
    }
    
    if (reg)
    {
        uint64_t REG=read_mem(cpu,cpu->pc+1,1);
        if (cpu->stat!=AOK) return ;
        cpu->rA=(REG>>4); cpu->rB=REG&15;
    }
    if (C)
    {
        cpu->valC=read_mem(cpu,cpu->pc+C,8);
        if (cpu->stat!=AOK) return ;
    }
    cpu->valP=cpu->pc+len;
}

void decode(CPU *cpu)
{
    cpu->valA=cpu->valB=0;
    switch (cpu->icode)
    {
        case I_RRMOVQ: case I_RMMOVQ: case I_ALU: case I_PUSHQ:
            cpu->valA=cpu->reg[cpu->rA];
            break;
        case I_POPQ: case I_RET:
            cpu->valA=cpu->reg[RSP];
            break;
    }
    switch (cpu->icode)
    {
        case I_ALU: case I_RMMOVQ: case I_MRMOVQ:
            cpu->valB=cpu->reg[cpu->rB];
            break;
        case I_PUSHQ: case I_POPQ: case I_CALL: case I_RET:
            cpu->valB=cpu->reg[RSP];
            break;
    }
}

void execute(CPU *cpu)
{
    /* TODO: 选择 ALU 操作数并计算 valE。OPq 更新 ZF、SF、OF。
       条件传送和跳转使用 check_cond 计算 cnd。使用无符号运算实现 64 位回绕。 */
    cpu->cnd = 0;
    uint64_t E=0;
    switch (cpu->icode)
    {
        case I_HALT: case I_NOP:
            E=0;
            break;
        case I_RRMOVQ:
            E=cpu->valA;
            cpu->cnd=check_cond(cpu,cpu->ifun);
            break;
        case I_IRMOVQ:
            E=cpu->valC;
            break;
        case I_RMMOVQ: case I_MRMOVQ:
            E=cpu->valB+cpu->valC;
            break;
        case I_ALU:
        {
            uint64_t a=cpu->valA,b=cpu->valB;
            switch (cpu->ifun)
            {
                case 0:
                    E=b+a;
                    cpu->of=(int)(((a^E)&(b^E))>>63);
                    break;
                case 1:
                    E=b-a;
                    cpu->of=(int)(((a^b)&(b^E))>>63);
                    break;
                case 2:
                    E=b&a;
                    cpu->of=0;
                    break;
                case 3: default:
                    E=b^a;
                    cpu->of=0;
                    break;
            }
            cpu->zf=(E==0);
            cpu->sf=(int)(E>>63);
            break;
        }
        case I_JMP:
            E=0;
            cpu->cnd=check_cond(cpu,cpu->ifun);
            break;
        case I_CALL: case I_PUSHQ:
            E=cpu->valB-8;
            break;
        case I_RET: case I_POPQ:
            E=cpu->valB+8;
            break;
        default:
            E=0;
            break;
    }
    cpu->valE=E;
}

void memory_stage(CPU *cpu)
{
    /* TODO: 根据指令访问内存。pushq 写入 valA，call 写入 valP。
       读取操作将结果写入 valM，使用 read_mem 和 write_mem 检查地址。 */
    
    cpu->valM = 0;
    switch (cpu->icode)
    {
        case I_RMMOVQ: case I_PUSHQ:
            write_mem(cpu,cpu->valE,8,cpu->valA);
            break;
        case I_CALL:
            write_mem(cpu,cpu->valE,8,cpu->valP);
            break;
        case I_MRMOVQ:
            cpu->valM=read_mem(cpu,cpu->valE,8);
            break;
        case I_POPQ: case I_RET:
            cpu->valM=read_mem(cpu,cpu->valA,8);
            break;
    }
}
void write_back(CPU *cpu)
{
    /* TODO: 选择 dstE、dstM 并写入寄存器。
       若两者均为 RSP，valM 应覆盖 valE。 */
    switch (cpu->icode)
    {
        case I_RRMOVQ:
            if (cpu->cnd) cpu->reg[cpu->rB]=cpu->valE;
            break;
        case I_IRMOVQ: case I_ALU:
            cpu->reg[cpu->rB]=cpu->valE;
            break;
        case I_MRMOVQ:
            cpu->reg[cpu->rA]=cpu->valM;
            break;
        case I_PUSHQ: case I_CALL: case I_RET:
            cpu->reg[RSP]=cpu->valE;
            break;
        case I_POPQ:
            cpu->reg[RSP]=cpu->valE;
            cpu->reg[cpu->rA]=cpu->valM;
            break;
    }
}

void update_pc(CPU *cpu)
{
    /* TODO: 按 call、条件跳转、ret 或顺序执行选择下一条指令的地址。 */
    switch (cpu->icode)
    {
        case I_CALL:
            cpu->pc=cpu->valC;
            break;
        case I_JMP:
            cpu->pc=cpu->cnd?cpu->valC:cpu->valP;
            break;
        case I_RET:
            cpu->pc=cpu->valM;
            break;
        default:
            cpu->pc=cpu->valP;
            break;
    }
}

