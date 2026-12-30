#include <unistd.h>

#include "platform.h"
#include "ast.h"
#include "codegen.h"
#include "driver.h"
#include "verify/verify.h"

typedef struct {
    Program program;
    Vec paths;
    Project *project;
    Package *own;
    char *std_dir;
    Sha256 hash;
} Loader;

typedef struct {
    int refinement, separation, functions, checked, cached;
    char *env_hash;
} Proofs;

static char *find_std(void) {
    const char *home = getenv("SVEN_HOME");
    if (home) return path_join(home, "lib");
    char *exe = executable_path();
    if (!exe) return "lib";
    char *dir = path_dir(exe), *local = path_join(dir, "lib");
    return file_exists(path_join(local, "std")) ? local : path_join(dir, "../lib/sven");
}

static Loader *loader_new(Project *project) {
    Loader *loader = xalloc(sizeof *loader);
    loader->project = project;
    loader->std_dir = find_std();
    sha256_init(&loader->hash);
    return loader;
}

static void hash_text(Loader *loader, const char *text) { sha256_update(&loader->hash, text, strlen(text) + 1); }

static char *display_path(const char *real) {
    char *cwd = resolve_path(".");
    if (cwd) {
        size_t len = strlen(cwd);
        if (!strncmp(real, cwd, len) && real[len] == '/') return str_format("%s", real + len + 1);
    }
    return str_format("%s", real);
}

static bool inside(const char *file, const char *dir) {
    char *real_file = resolve_path(file), *real_dir = resolve_path(dir);
    if (!real_file || !real_dir) return true;
    size_t len = strlen(real_dir);
    return !strncmp(real_file, real_dir, len) && real_file[len] == '/' && is_package_file(real_file + len + 1);
}

static Module *load(Loader *loader, const char *path, Package *package, char *lib, Loc loc);

static void load_import(Loader *loader, Module *module, const char *real, Package *package, Import *import) {
    if (import->is_string) {
        size_t len = strlen(import->path);
        if (len < 5 || strcmp(import->path + len - 5, ".sven")) {
            diag_error(import->loc, "import", "imported files must end with '.sven'");
            return;
        }
        char *file = path_join(path_dir(real), import->path);
        char *root = package ? package->dir : module->lib ? loader->std_dir : NULL;
        if (root && !inside(file, root)) {
            diag_error(import->loc, "security", "a library cannot import files outside of its package");
            return;
        }
        import->target = load(loader, file, package, module->lib, import->loc);
        return;
    }
    size_t head_len = strcspn(import->path, ".");
    char *head = str_format("%.*s", (int)head_len, import->path);
    char *rest = str_format("%s", import->path[head_len] ? import->path + head_len + 1 : "");
    for (char *p = rest; *p; p++)
        if (*p == '.') *p = '/';
    if (!strcmp(head, "std")) {
        char *file = str_format("%s/std/%s.sven", loader->std_dir, rest);
        import->target = load(loader, file, NULL, "std", import->loc);
        return;
    }
    bool declared = false;
    if (package) {
        for (int i = 0; i < package->deps.len; i++) declared |= !strcmp(package->deps.items[i], head);
    } else if (loader->project) {
        for (int i = 0; i < loader->project->manifest->deps.len; i++)
            declared |= !strcmp(((Dependency *)loader->project->manifest->deps.items[i])->name, head);
    }
    Package *target = declared ? find_package(&loader->project->packages, head) : NULL;
    if (!target) {
        diag_error(import->loc, "import", "unknown library '%s'; add it with 'sven install'", head);
        return;
    }
    char *file = str_format("%s/%s.sven", library_root(target->dir), *rest ? rest : "lib");
    if (!inside(file, target->dir)) {
        diag_error(import->loc, "security", "library file escapes its package");
        return;
    }
    import->target = load(loader, file, target, target->name, import->loc);
}

static Module *load(Loader *loader, const char *path, Package *package, char *lib, Loc loc) {
    char *real = resolve_path(path);
    char *text = real ? read_text(real) : NULL;
    if (!text) {
        diag_error(loc, "import", "cannot open '%s'", path);
        return NULL;
    }
    for (int i = 0; i < loader->paths.len; i++)
        if (!strcmp(loader->paths.items[i], real)) return loader->program.modules.items[i];
    Module *module = xalloc(sizeof *module);
    module->source = (Source){display_path(real), text};
    module->lib = lib;
    if (package && package == loader->own) vec_push(&module->granted, "*");
    else if (package) module->granted = *manifest_grants(loader->project->manifest, package->name);
    hash_text(loader, real);
    hash_text(loader, text);
    for (int i = 0; i < module->granted.len; i++) hash_text(loader, module->granted.items[i]);
    vec_push(&loader->paths, real);
    vec_push(&loader->program.modules, module);
    parse_module(module);
    for (int i = 0; i < module->imports.len; i++)
        load_import(loader, module, real, package, module->imports.items[i]);
    return module;
}

static void load_library(Loader *loader, Package *package) {
    Vec files = {0};
    char *root = library_root(package->dir);
    list_package_files(root, &files);
    for (int i = 0; i < files.len; i++) {
        size_t len = strlen(files.items[i]);
        if (len >= 5 && !strcmp((char *)files.items[i] + len - 5, ".sven"))
            load(loader, path_join(root, files.items[i]), package, package->name, (Loc){0});
    }
}

static char *cache_base(Project *project, const char *file) {
    if (project) return path_join(project->root, ".sven/cache");
    char *resolved = file ? resolve_path(file) : resolve_path(".");
    if (!resolved) resolved = str_format("%s", file ? file : ".");
    return temp_path(str_format("sven-cache-%s", cache_id(resolved)));
}

static bool front_end(Loader *loader, Proofs *proofs, const char *cache_root) {
    if (diag_errors || !check_program(&loader->program)) return false;
    proofs->env_hash = cache_env_hash(&loader->program);
    for (int i = 0; i < loader->program.funcs.len; i++) {
        Func *func = loader->program.funcs.items[i];
        proofs->functions += !func->is_extern && !func->is_predicate;
    }
    VerifyCache cache = {0};
    if (cache_root) {
        cache.directory = cache_subdir(cache_root, "verify");
        cache.env_hash = proofs->env_hash;
    }
    bool ok = verify_program(&loader->program, &proofs->refinement, &proofs->separation,
                             cache_root ? &cache : NULL);
    proofs->checked = cache.checked_functions;
    proofs->cached = cache.cached_functions;
    return ok;
}

static void print_verification(const Proofs *proofs) {
    if (proofs->cached)
        printf("verified: %d refinement and %d separation obligations (%d of %d functions checked, %d cached)\n",
               proofs->refinement, proofs->separation, proofs->checked, proofs->functions, proofs->cached);
    else
        printf("verified: %d refinement and %d separation obligations\n", proofs->refinement, proofs->separation);
}

static void stop_on_errors(void) {
    fprintf(stderr, "sven: %d %s\n", diag_errors, diag_errors == 1 ? "error" : "errors");
    exit(1);
}

static void link_binary(const Vec *objects, const char *binary) {
    const char *linker = getenv("SVEN_LINKER");
    char **argv = xalloc(sizeof *argv * (objects->len + 4));
    int count = 0;
    argv[count++] = (char *)(linker ? linker : DEFAULT_LINKER);
    for (int i = 0; i < objects->len; i++) argv[count++] = objects->items[i];
    argv[count++] = "-o";
    argv[count++] = (char *)binary;
    argv[count] = NULL;
    if (run_tool(argv, NULL, NULL, false)) fatal("linking failed");
}

static void compile_objects(const char *cache_root, Program *program, const char *env_hash, bool release,
                            Vec *objects, int *compiled, int *cached) {
    char *dir = cache_subdir(cache_root, "objects");
    CodegenSession *session = codegen_session_new(release);
    for (int i = 0; i < program->funcs.len; i++) {
        Func *func = program->funcs.items[i];
        if (func->is_extern || func->is_predicate) continue;
        char *key = cache_codegen_key(env_hash, func, release);
        char *id = cache_id(func->full_name);
        char *object = path_join(dir, str_format("%s.o", id));
        char *key_path = path_join(dir, str_format("%s.key", id));
        char *stored = file_exists(object) ? read_text(key_path) : NULL;
        if (stored && !strcmp(stored, key)) {
            (*cached)++;
        } else {
            codegen_function(session, program, func, object);
            write_text(key_path, key);
            (*compiled)++;
        }
        vec_push(objects, object);
    }
    codegen_session_free(session);
}

static bool has_main(const Program *program) {
    for (int i = 0; i < program->funcs.len; i++)
        if (!strcmp(((Func *)program->funcs.items[i])->full_name, "main")) return true;
    return false;
}

bool driver_check_package(Project *project, Package *package, bool own) {
    verify_configure(false, NULL);
    Loader *loader = loader_new(project);
    if (own) loader->own = package;
    load_library(loader, package);
    Proofs proofs = {0};
    if (!front_end(loader, &proofs, NULL)) return false;
    char *build = path_join(project->root, ".sven/build");
    make_dirs(build);
    codegen(&loader->program, str_format("%s/%s.o", build, package->name), NULL, false);
    return true;
}

static Project *resolved_project(bool required) {
    Project *project = project_open(required);
    if (!project) return NULL;
    Resolve options = {0};
    project_resolve(project, &options);
    lock_write(project->root, &project->packages);
    return project;
}

static bool load_project(Loader *loader) {
    Project *project = loader->project;
    char *entry = path_join(project->root, project->manifest->entry);
    if (file_exists(entry)) {
        load(loader, entry, NULL, NULL, (Loc){0});
        return true;
    }
    Package *own = xalloc(sizeof *own);
    own->name = project->manifest->name;
    own->dir = project->root;
    for (int i = 0; i < project->manifest->deps.len; i++)
        vec_push(&own->deps, ((Dependency *)project->manifest->deps.items[i])->name);
    if (!file_exists(path_join(library_root(own->dir), "lib.sven")))
        fatal("neither '%s' nor 'lib.sven' exists", project->manifest->entry);
    loader->own = own;
    load_library(loader, own);
    return false;
}

char *driver_build(BuildOptions options) {
    Project *project = resolved_project(true);
    Loader *loader = loader_new(project);
    bool application = load_project(loader);
    hash_text(loader, SVEN_VERSION);
    hash_text(loader, options.release ? "release" : "debug");
    char *build = path_join(project->root, "build"), *name = project->manifest->name;
    char *base = str_format("%s/%s", build, name), *object = str_format("%s.o", base);
    char *binary = str_format("%s" EXE_SUFFIX, base);
    char *stamp = str_format("%s.stamp", base), *llvm = str_format("%s.ll", base);
    char digest[65];
    sha256_hex(&loader->hash, digest);
    char *previous = read_text(stamp);
    if (!diag_errors && !options.emit_llvm && !options.explain && !options.smt && previous &&
        !strcmp(previous, digest) && file_exists(application ? binary : object)) {
        printf("%s is up to date\n", name);
        return application ? binary : NULL;
    }
    unlink(stamp);
    verify_configure(options.explain, options.smt);
    char *cache_dir = cache_base(project, NULL);
    const char *cache = !options.explain && !options.smt ? cache_dir : NULL;
    Proofs proofs = {0};
    if (!front_end(loader, &proofs, cache)) stop_on_errors();
    if (application && !has_main(&loader->program)) fatal("'%s' has no 'main' function", project->manifest->entry);
    make_dirs(build);
    if (application && !options.emit_llvm) {
        Vec objects = {0};
        int compiled = 0, cached = 0;
        compile_objects(cache_dir, &loader->program, proofs.env_hash, options.release, &objects, &compiled, &cached);
        link_binary(&objects, binary);
        write_text(stamp, digest);
        print_verification(&proofs);
        printf("compiled: %d of %d functions (%d cached)\n", compiled, proofs.functions, cached);
    } else {
        codegen(&loader->program, object, options.emit_llvm ? llvm : NULL, options.release);
        if (application) {
            Vec objects = {0};
            vec_push(&objects, object);
            link_binary(&objects, binary);
        }
        write_text(stamp, digest);
        print_verification(&proofs);
    }
    printf("built %s\n", display_path(application ? binary : object));
    return application ? binary : NULL;
}

void driver_verify(const char *file, BuildOptions options) {
    Project *project = resolved_project(!file);
    Loader *loader = loader_new(project);
    if (file) load(loader, file, NULL, NULL, (Loc){0});
    else load_project(loader);
    verify_configure(options.explain, options.smt);
    char *cache_dir = cache_base(project, file);
    const char *cache = !options.explain && !options.smt ? cache_dir : NULL;
    Proofs proofs = {0};
    if (!front_end(loader, &proofs, cache)) stop_on_errors();
    if (proofs.cached)
        printf("verification passed: %d functions, %d refinement and %d separation obligations proven "
               "(%d checked, %d cached)\n",
               proofs.functions, proofs.refinement, proofs.separation, proofs.checked, proofs.cached);
    else
        printf("verification passed: %d functions, %d refinement and %d separation obligations proven\n",
               proofs.functions, proofs.refinement, proofs.separation);
}

void driver_compile(const char *file, const char *output, BuildOptions options) {
    Project *project = resolved_project(false);
    Loader *loader = loader_new(project);
    load(loader, file, NULL, NULL, (Loc){0});
    verify_configure(options.explain, options.smt);
    char *cache_dir = cache_base(project, file);
    const char *cache = !options.explain && !options.smt ? cache_dir : NULL;
    Proofs proofs = {0};
    if (!front_end(loader, &proofs, cache)) stop_on_errors();
    if (!has_main(&loader->program)) fatal("'%s' has no 'main' function", file);
    if (!output) {
        const char *path = portable_path(file), *base = strrchr(path, '/');
        base = base ? base + 1 : path;
        output = str_format("%.*s", (int)strcspn(base, "."), base);
    }
    const char *binary = (strlen(output) >= strlen(EXE_SUFFIX) &&
                          !strcmp(output + strlen(output) - strlen(EXE_SUFFIX), EXE_SUFFIX))
                             ? output
                             : str_format("%s" EXE_SUFFIX, output);
    if (options.emit_llvm) {
        char *object = str_format("%s.o", output);
        codegen(&loader->program, object, str_format("%s.ll", output), options.release);
        Vec objects = {0};
        vec_push(&objects, object);
        link_binary(&objects, binary);
        unlink(object);
    } else {
        Vec objects = {0};
        int compiled = 0, cached = 0;
        compile_objects(cache_dir, &loader->program, proofs.env_hash, options.release, &objects, &compiled, &cached);
        link_binary(&objects, binary);
        printf("compiled: %d of %d functions (%d cached)\n", compiled, proofs.functions, cached);
    }
}
