#ifndef SVEN_CODEGEN_H
#define SVEN_CODEGEN_H

#include "ast.h"

typedef struct CodegenSession CodegenSession;

CodegenSession *codegen_session_new(bool release);
void codegen_session_free(CodegenSession *session);
void codegen_function(CodegenSession *session, Program *program, Func *func, const char *object_path);
void codegen(Program *program, const char *object_path, const char *llvm_path, bool release);

#endif
