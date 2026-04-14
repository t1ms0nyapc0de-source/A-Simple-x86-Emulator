#include <stdio.h>
#include <stdint.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

using namespace std;

enum MainRegisters {
    R_EAX = 0,
    R_EBX,
    R_ECX,
    R_EDX,
    R_ESI,
    R_EDI,
    R_EBP,
    R_ESP,
    R_EIP,
    R_EFLAGS,
    R_COUNT
};

enum EFlags {
    CF = 1 << 0,   // carry flag
    ZF = 1 << 6,   // zero flag
    SF = 1 << 7,   // sign flag
    OF = 1 << 11,  // overflow flag
};

enum SubRegisters16 {
    R_AX = 0,  // maps to same index as R_EAX
    R_BX,      // maps to same index as R_EBX
    R_CX,
    R_DX,
    R_SI,      // same index as R_ESI
    R_DI,      // same index as R_EDI
    R_BP,      // same index as R_EBP
    R_SP,      // same index as R_ESP
    R_COUNT_16
};

enum SubRegisters8Low {
    R_AL = 0,  // maps to same index as R_EAX
    R_BL,
    R_CL,
    R_DL,
    R_COUNT_8L
};

enum SubRegisters8High {
    R_AH = 0,  // maps to same index as R_EAX
    R_BH,
    R_CH,
    R_DH,
    R_COUNT_8H
};
 


//memory storage
#define maxmem 1024*1024
uint8_t memory[maxmem];
//register storage
uint32_t reg[R_COUNT];


//bit conversion
//high bit to low bit
//convert 32 bit to 16(unassign)
uint16_t conv32to16_u(uint32_t x){
   return x & 0xFFFF;
}
//convert 16 bit to low/up 8 (unassign)
uint8_t conv16tolow8_u(uint16_t x){
   return x & 0xFF;
}
uint8_t conv16toup8_u(uint16_t x){
   return (x>>8) & 0xFF;
}
//convert 32 bit to 16(assign)
int16_t conv32to16_a(int32_t x){
  return (int16_t)x;
}
//convert 16 bit to 8(assign)
int8_t conv16tolow8_a(int16_t x){
  return (int8_t)x;
}
int8_t conv16tohigh8_a(int16_t x){
  return (int8_t)(x>>8);
}
//low bit to high bit
//8 to 16 bit 
uint16_t zext8to16(uint8_t low,uint8_t high){ //unasign
  uint16_t result=((uint16_t)high<<8) | low;
  return result;
}
int16_t sext8to16(int8_t low,int8_t high){  //signed
  int16_t result=((int16_t)high<<8) | (uint8_t)low;
  return result;
}
//16 to 32 bit
uint32_t zext16to32(uint16_t x){
    return (uint32_t) (x);
}
int32_t sext16to32(int16_t x){
    return (int32_t) (x);
}



//fetch decode execute cycle

//fetch
uint8_t fetch8(){
  auto val=memory[reg[R_EIP]];
  reg[R_EIP]++;
  return val;
}

uint16_t fetch16(){
  uint16_t *temp= (uint16_t*) (&memory[reg[R_EIP]]);
  auto val=*temp;
  reg[R_EIP]+=2;
  return val;
}

uint32_t fetch32(){
  uint32_t *temp= (uint32_t*) (&memory[reg[R_EIP]]);
  auto val=*temp;
  reg[R_EIP]+=4;
  return val;
}

//decode


struct ModRm{
  uint8_t mod :2;  //register or memory operand
  uint8_t reg :3;  // register operand / opcode extension
  uint8_t rm :3;   // 00=mem, 01=mem+disp8, 10=mem+disp32, 11=reg
};

//Bit:  7  6 | 5  4  3 | 2  1  0
//      mod  |   reg   |   r/m

ModRm decode_modrm(){
  uint8_t byte=fetch8();
  ModRm m;
  m.rm=byte & 0x07;
  m.reg=(byte>>3) & 0x07;
  m.mod=(byte>>6) & 0x03;
  return m;
}
uint8_t getreg_index(uint8_t reg_field){  //write with index of reg
    static const uint8_t map[8] = {
        R_EAX, R_ECX, R_EDX, R_EBX,
        R_ESP, R_EBP, R_ESI, R_EDI
    };
    return map[reg_field];
}
uint32_t getreg(uint8_t reg_field){    //read
  static const uint8_t map[8] = {
        R_EAX, R_ECX, R_EDX, R_EBX,
        R_ESP, R_EBP, R_ESI, R_EDI
    };
    return reg[map[reg_field]];
}
uint32_t getrm_32(ModRm m){
  if(m.mod==0b11){
    return getreg(m.rm);
  }

  uint32_t addr = reg[getreg_index(m.rm)];

  if(m.mod ==0b01){
    addr+=(int8_t)fetch8();
  }else if(m.mod ==0b10){
    addr+=(int32_t)fetch32();
  }
  
  return *(uint32_t*)(&memory[addr]);
}

void setrm_32(ModRm m, uint32_t val) {
    if (m.mod == 0b11) {
        reg[getreg_index(m.rm)] = val;   // write to register
        return;
    }

    uint32_t addr = reg[getreg_index(m.rm)];
    if (m.mod == 0b01) addr += (int8_t)fetch8();
    else if (m.mod == 0b10) addr += (int32_t)fetch32();

    *(uint32_t*)(&memory[addr]) = val;   // write to memory
}
void update_flags(uint32_t dst, uint32_t src, uint64_t result) {
    // zero flag
    if ((result & 0xFFFFFFFF) == 0)
        reg[R_EFLAGS] |= ZF;
    else
        reg[R_EFLAGS] &= ~ZF;

    // sign flag
    if (result & 0x80000000)
        reg[R_EFLAGS] |= SF;
    else
        reg[R_EFLAGS] &= ~SF;

    // carry flag
    if (result > 0xFFFFFFFF)
        reg[R_EFLAGS] |= CF;
    else
        reg[R_EFLAGS] &= ~CF;

    // overflow flag
    if ((~(dst ^ src) & (dst ^ result) & 0x80000000))
        reg[R_EFLAGS] |= OF;
    else
        reg[R_EFLAGS] &= ~OF;
}
void dump_registers() {
    printf("EAX=%08X EBX=%08X ECX=%08X EDX=%08X\n",
        reg[R_EAX], reg[R_EBX], reg[R_ECX], reg[R_EDX]);
    printf("ESI=%08X EDI=%08X EBP=%08X ESP=%08X\n",
        reg[R_ESI], reg[R_EDI], reg[R_EBP], reg[R_ESP]);
    printf("EIP=%08X EFLAGS=%08X\n",
        reg[R_EIP], reg[R_EFLAGS]);
}


void decode_execute(){
  uint8_t opcode=fetch8();
  switch (opcode) {
        case 0x90: 
          break;
        case 0x8B:{
          ModRm m =decode_modrm();
          uint32_t src=getrm_32(m);
          reg[getreg_index(m.reg)]=src;
          break;
        }
        case 0xB8: case 0xB9: case 0xBA: case 0xBB:
        case 0xBC: case 0xBD: case 0xBE: case 0xBF: {
           uint8_t idx = getreg_index(opcode - 0xB8);
          reg[idx] = fetch32();
          break;
        } 
        case 0x89:{
           ModRm m = decode_modrm();
           uint32_t src = getreg(m.reg);        // source: register
           setrm_32(m, src);                    // dest: register or memory
           break;
        }
        case 0x01: {  // ADD r/m32, r32
        ModRm m = decode_modrm();
        uint32_t src = getreg(m.reg);
        uint32_t dst = getrm_32(m);
        uint64_t result = (uint64_t)dst + src;
        setrm_32(m, (uint32_t)result);
        update_flags(dst, src, result);
        break;
        }
        case 0x29: {  // SUB r/m32, r32
         ModRm m = decode_modrm();
         uint32_t src = getreg(m.reg);
         uint32_t dst = getrm_32(m);
         uint64_t result = (uint64_t)dst - src;
         setrm_32(m, (uint32_t)result);
         update_flags(dst, src, result);
         break;
        }
        case 0x39: {  // CMP r/m32, r32  (SUB but discard result)
        ModRm m = decode_modrm();
        uint32_t src = getreg(m.reg);
        uint32_t dst = getrm_32(m);
        uint64_t result = (uint64_t)dst - src;
        update_flags(dst, src, result);  // only flags, no write back
        break;
        }
        // JMP short (relative offset)
        case 0xEB: {
        int8_t offset = (int8_t)fetch8();
        reg[R_EIP] += offset;
        break;
        }

        // JMP near (32 bit relative offset)
        case 0xE9: {
        int32_t offset = (int32_t)fetch32();
        reg[R_EIP] += offset;
        break;
        }

        // JE - jump if equal (ZF=1)
        case 0x74: {
        int8_t offset = (int8_t)fetch8();
        if (reg[R_EFLAGS] & ZF)
          reg[R_EIP] += offset;
        break;
        }

        // JNE - jump if not equal (ZF=0)
        case 0x75: {
        int8_t offset = (int8_t)fetch8();
        if (!(reg[R_EFLAGS] & ZF))
           reg[R_EIP] += offset;
        break;
        }

        // JL - jump if less (SF != OF)
        case 0x7C: {
        int8_t offset = (int8_t)fetch8();
        bool sf = reg[R_EFLAGS] & SF;
        bool of = reg[R_EFLAGS] & OF;
        if (sf != of)
          reg[R_EIP] += offset;
         break;
        }

        // JGE - jump if greater or equal (SF == OF)
        case 0x7D: {
        int8_t offset = (int8_t)fetch8();
        bool sf = reg[R_EFLAGS] & SF;
        bool of = reg[R_EFLAGS] & OF;
        if (sf == of)
          reg[R_EIP] += offset;
        break;
        }
        // PUSH r32 (0x50-0x57)
        case 0x50: case 0x51: case 0x52: case 0x53:
        case 0x54: case 0x55: case 0x56: case 0x57: {
            uint32_t val = getreg(opcode - 0x50);
            reg[R_ESP] -= 4;
            *(uint32_t*)(&memory[reg[R_ESP]]) = val;
            break;
        }

        // POP r32 (0x58-0x5F)
        case 0x58: case 0x59: case 0x5A: case 0x5B:
        case 0x5C: case 0x5D: case 0x5E: case 0x5F: {
            uint32_t val = *(uint32_t*)(&memory[reg[R_ESP]]);
            reg[getreg_index(opcode - 0x58)] = val;
            reg[R_ESP] += 4;
            break;
        }

        // CALL near (0xE8)
        case 0xE8: {
            int32_t offset = (int32_t)fetch32();
            reg[R_ESP] -= 4;
            *(uint32_t*)(&memory[reg[R_ESP]]) = reg[R_EIP]; // push return address
            reg[R_EIP] += offset;                            // jump to function
            break;
        }

        // RET (0xC3)
        case 0xC3: {
            reg[R_EIP] = *(uint32_t*)(&memory[reg[R_ESP]]); // pop return address
            reg[R_ESP] += 4;
            break;
        }

        // INC r32 (0x40-0x47)
        case 0x40: case 0x41: case 0x42: case 0x43:
        case 0x44: case 0x45: case 0x46: case 0x47: {
            uint8_t idx = getreg_index(opcode - 0x40);
            uint32_t dst = reg[idx];
            uint64_t result = (uint64_t)dst + 1;
            reg[idx] = (uint32_t)result;
            update_flags(dst, 1, result);
            break;
        }

        // DEC r32 (0x48-0x4F)
        case 0x48: case 0x49: case 0x4A: case 0x4B:
        case 0x4C: case 0x4D: case 0x4E: case 0x4F: {
            uint8_t idx = getreg_index(opcode - 0x48);
            uint32_t dst = reg[idx];
            uint64_t result = (uint64_t)dst - 1;
            reg[idx] = (uint32_t)result;
            update_flags(dst, 1, result);
            break;
        }
        // AND r/m32, r32 (0x21)
        case 0x21: {
            ModRm m = decode_modrm();
            uint32_t src = getreg(m.reg);
            uint32_t dst = getrm_32(m);
            uint32_t result = dst & src;
            setrm_32(m, result);
            update_flags(dst, src, result);
            break;
        }

        // OR r/m32, r32 (0x09)
        case 0x09: {
            ModRm m = decode_modrm();
            uint32_t src = getreg(m.reg);
            uint32_t dst = getrm_32(m);
            uint32_t result = dst | src;
            setrm_32(m, result);
            update_flags(dst, src, result);
            break;
        }

        // XOR r/m32, r32 (0x31)
        case 0x31: {
            ModRm m = decode_modrm();
            uint32_t src = getreg(m.reg);
            uint32_t dst = getrm_32(m);
            uint32_t result = dst ^ src;
            setrm_32(m, result);
            update_flags(dst, src, result);
            break;
        }
        // LEA r32, m (0x8D) - loads address itself, not value at address
        case 0x8D: {
            ModRm m = decode_modrm();
            uint32_t addr = reg[m.rm];
            if (m.mod == 0b01) addr += (int8_t)fetch8();
            else if (m.mod == 0b10) addr += (int32_t)fetch32();
            reg[getreg_index(m.reg)] = addr;  // store address, not value
            break;
        }
        // JG - jump if greater (ZF=0 and SF==OF)
        case 0x7F: {
            int8_t offset = (int8_t)fetch8();
            bool sf = reg[R_EFLAGS] & SF;
            bool of = reg[R_EFLAGS] & OF;
            if (!(reg[R_EFLAGS] & ZF) && (sf == of))
                reg[R_EIP] += offset;
            break;
        }

        // JLE - jump if less or equal (ZF=1 or SF!=OF)
        case 0x7E: {
            int8_t offset = (int8_t)fetch8();
            bool sf = reg[R_EFLAGS] & SF;
            bool of = reg[R_EFLAGS] & OF;
            if ((reg[R_EFLAGS] & ZF) || (sf != of))
                reg[R_EIP] += offset;
            break;
        }

        // HLT (0xF4)
        case 0xF4: {
            dump_registers();
            printf("HLT\n");
            exit(0);
        }
        
        default:
            printf("Unknown opcode: 0x%02X at EIP=0x%08X\n", opcode, reg[R_EIP]-1);
            break;
    }
  

}





int main(int argc, char* argv[]) { 
    // initialize registers
    reg[R_ESP] = maxmem - 1;
    reg[R_EIP] = 0;

    if(argc < 2) {
        printf("usage:./emulator <program.bin> \n");
        return 1;
    }

    // load binary file
    FILE* f = fopen(argv[1], "rb");
    if(!f) {
        printf("error: cannot open %s\n", argv[1]);
        return 1;
    }

    size_t bytes_read = fread(memory, 1, maxmem, f);
    fclose(f);
    printf("loaded %zu bytes\n", bytes_read);

    // main loop
    while(1) {
        decode_execute();
    }

    return 0;
}