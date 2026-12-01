/* FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE. */
/* elf.h -- the part of <elf.h> that FPDoom's pack_reloc.c uses, for hosts without one (macOS).
 * Written for FP_Symbian from the ELF specification (System V ABI, ARM ELF), not copied from any libc.
 * probes/build.sh adds this directory to pack_reloc's include path only on the Mac. */
#ifndef FPSYM_ELFCOMPAT_H
#define FPSYM_ELFCOMPAT_H
#include <stdint.h>

#define EI_NIDENT 16
#define ELFMAG "\177ELF"
#define SELFMAG 4

typedef struct {
	unsigned char e_ident[EI_NIDENT];
	uint16_t e_type, e_machine;
	uint32_t e_version, e_entry, e_phoff, e_shoff, e_flags;
	uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
} Elf32_Ehdr;

typedef struct {
	uint32_t sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, sh_link, sh_info, sh_addralign, sh_entsize;
} Elf32_Shdr;

typedef struct { uint32_t r_offset, r_info; } Elf32_Rel;
typedef struct { uint32_t r_offset, r_info; int32_t r_addend; } Elf32_Rela;

#define SHT_RELA 4
#define SHT_REL 9
#define ELF32_R_SYM(i) ((i) >> 8)
#define ELF32_R_TYPE(i) ((unsigned char)(i))
#define R_ARM_RELATIVE 23

#endif
