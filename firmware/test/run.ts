// `bun run test:firmware [filter]` — compiles firmware/dac's real main.cpp against firmware/test/fakes and runs its
// host tests. No ESP32, PlatformIO or Wokwi needed; just a C++17 compiler (CXX, default g++).
import { mkdirSync } from 'node:fs';

const dir = import.meta.dir;
const build = `${dir}/.build`;
const cxx = process.env.CXX ?? 'g++';
const filter = process.argv.slice(2);

mkdirSync(build, { recursive: true });

const compile = Bun.spawnSync(
  [cxx, '-std=c++17', '-O0', '-g', '-Wall', '-Wextra', '-Wno-unused-parameter',
    `-I${dir}/fakes`, `-I${dir}`, `${dir}/dac.test.cpp`, '-o', `${build}/dac`],
  { stdout: 'inherit', stderr: 'inherit' },
);
if (compile.exitCode !== 0) process.exit(1);

const run = Bun.spawnSync([`${build}/dac`, ...filter], { stdout: 'inherit', stderr: 'inherit' });
process.exit(run.exitCode ?? 1);
