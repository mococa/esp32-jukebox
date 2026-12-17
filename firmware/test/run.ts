// `bun run test:firmware [filter]` — compiles each firmware's real main.cpp against firmware/test/fakes and runs
// its host tests. No ESP32, PlatformIO or Wokwi needed; just a C++17 compiler (CXX, default g++).
import { mkdirSync } from 'node:fs';

const dir = import.meta.dir;
const build = `${dir}/.build`;
const cxx = process.env.CXX ?? 'g++';
const filter = process.argv.slice(2);

mkdirSync(build, { recursive: true });

// m5 is built like the Wokwi image (-DSIM_BUILD) so the serial console (CARD/VOL) is covered too
const suites = [
  { name: 'm5', flags: ['-DSIM_BUILD'] },
  { name: 'dac', flags: [] as string[] },
];

let failed = false;
for (const { name, flags } of suites) {
  console.log(`\n== ${name} ==`);
  const compile = Bun.spawnSync(
    [cxx, '-std=c++17', '-O0', '-g', '-Wall', '-Wextra', '-Wno-unused-parameter', ...flags,
      `-I${dir}/fakes`, `-I${dir}`, `${dir}/${name}.test.cpp`, '-o', `${build}/${name}`],
    { stdout: 'inherit', stderr: 'inherit' },
  );
  if (compile.exitCode !== 0) { failed = true; continue; }

  const run = Bun.spawnSync([`${build}/${name}`, ...filter], { stdout: 'inherit', stderr: 'inherit' });
  if (run.exitCode !== 0) failed = true;
}

process.exit(failed ? 1 : 0);
