/*
 * symbols.h - Scoped symbol table and storage allocator.
 *
 * Scalars live in registers, arrays/matrices live in the CPU's 64-word data
 * memory. Allocation is stack-disciplined: entering a scope remembers the
 * current allocation high-water marks, leaving it restores them, so registers
 * and memory are reclaimed at block/inline boundaries.
 *
 * Register numbering is the standard RISC-V 0..31. See reg_name() for the ABI
 * spelling emitted into the assembly.
 */
#ifndef SYMBOLS_H
#define SYMBOLS_H

typedef enum { SYM_SCALAR, SYM_ARRAY } SymKind;

typedef struct {
    char   *name;      /* owned copy                                  */
    SymKind kind;
    int     reg;       /* SYM_SCALAR: register number 0..31           */
    int     base;      /* SYM_ARRAY: byte base address in data memory */
    int     dim0;      /* SYM_ARRAY: rows (or length for a vector)     */
    int     dim1;      /* SYM_ARRAY: columns; 0 for a 1-D vector       */
} Symbol;

typedef struct SymTable SymTable;

/* Create / destroy the table. `data_words` is the size of the target's data
 * memory (64 for this CPU). */
SymTable *sym_new(int data_words);
void      sym_free(SymTable *t);

/* Scope management (LIFO). */
void sym_scope_enter(SymTable *t);
void sym_scope_leave(SymTable *t);

/* Declare a scalar; allocates a variable register. Returns the Symbol, or
 * NULL if no registers remain (message printed to stderr). */
Symbol *sym_declare_scalar(SymTable *t, const char *name, int line);

/* Declare an array/matrix; allocates `dim0*max(dim1,1)` words of data memory.
 * dim1==0 means a 1-D vector. Returns the Symbol, or NULL if out of data
 * memory (message printed). */
Symbol *sym_declare_array(SymTable *t, const char *name, int dim0, int dim1, int line);

/* Look up a name in the innermost-first scope order. NULL if undeclared. */
Symbol *sym_lookup(SymTable *t, const char *name);

/* Reserve a scalar register bound to `name` at a specific register (used to
 * bind inlined-function parameters). Returns the Symbol or NULL on failure. */
Symbol *sym_declare_scalar_reg(SymTable *t, const char *name, int reg);

/* ABI spelling of a register number, e.g. 10 -> "a0". */
const char *reg_name(int reg);

#endif /* SYMBOLS_H */
