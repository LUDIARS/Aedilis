import { execFileSync } from "node:child_process";
import { existsSync, mkdtempSync, readdirSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const root = fileURLToPath(new URL("../", import.meta.url));
const workspace = process.env.LUDIARS_WORKSPACE ?? (process.platform === "win32" ? "E:/Document/Ars" : resolve(root, ".."));
const portus = process.env.PORTUS_SOURCE_DIR ?? join(workspace, "Portus", "cpp");
const build = mkdtempSync(join(tmpdir(), "aedilis-ctest-"));
// LUDIARS builds C/C++ with clang only. On Windows, run this from a vcvars64 shell with LLVM and Ninja on PATH.
// CC and CXX pick another clang (Ubuntu's clang 18 cannot build Aedilis: its libstdc++ hides std::expected).
const generator = process.platform === "win32"
  ? ["-G", "Ninja", "-DCMAKE_C_COMPILER=clang-cl", "-DCMAKE_CXX_COMPILER=clang-cl", "-DCMAKE_LINKER=lld-link"]
  : ["-G", "Ninja", `-DCMAKE_C_COMPILER=${process.env.CC ?? "clang"}`, `-DCMAKE_CXX_COMPILER=${process.env.CXX ?? "clang++"}`];
// CMake's FindPostgreSQL does not search every installed version on Windows; point it at the newest one.
const findPostgresRoot = () => {
  if (process.env.PostgreSQL_ROOT || process.platform !== "win32") return null;
  const base = join(process.env.ProgramFiles ?? "C:/Program Files", "PostgreSQL");
  if (!existsSync(base)) return null;
  const versions = readdirSync(base).filter(name => existsSync(join(base, name, "include", "libpq-fe.h")))
    .sort((a, b) => Number.parseFloat(b) - Number.parseFloat(a));
  return versions.length ? join(base, versions[0]) : null;
};
const postgresRoot = findPostgresRoot();
const run = (command, args) => execFileSync(command, args, { cwd: root, stdio: "inherit", windowsHide: true });
try {
  let loricaOption;
  if (process.env.Lorica_DIR) {
    loricaOption = `-DLorica_DIR=${process.env.Lorica_DIR}`;
  } else {
    const source = process.env.LORICA_SOURCE_DIR ?? join(workspace, "Lorica");
    const loricaBuild = join(build, "lorica");
    const prefix = join(build, "prefix");
    run("cmake", ["-S", source, "-B", loricaBuild, ...generator, "-DCMAKE_BUILD_TYPE=Release", "-DLORICA_BUILD_PROTECTION=OFF",
      "-DLORICA_BUILD_CONTRACTS=OFF", "-DLORICA_BUILD_TESTS=OFF", `-DCMAKE_INSTALL_PREFIX=${prefix}`]);
    run("cmake", ["--install", loricaBuild, "--config", "Release"]);
    loricaOption = `-DCMAKE_PREFIX_PATH=${prefix}`;
  }
  const backend = join(build, "backend");
  run("cmake", ["-S", "cpp", "-B", backend, ...generator, "-DBUILD_TESTING=ON",
    "-DCMAKE_BUILD_TYPE=Release", `-DPORTUS_SOURCE_DIR=${portus}`, loricaOption,
    ...(postgresRoot ? [`-DPostgreSQL_ROOT=${postgresRoot}`] : [])]);
  run("cmake", ["--build", backend, "--config", "Release"]);
  run("ctest", ["--test-dir", backend, "-C", "Release", "--no-tests=error", "--output-on-failure"]);
} finally {
  rmSync(build, { recursive: true, force: true });
}
