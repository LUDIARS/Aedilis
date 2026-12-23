// The C++ manifest must equal JSON.stringify of the Node service's manifest, byte for byte.
// Usage: node corpus_manifest_parity.mjs <printer executable>. Remove it with server/ in stage 10.
import { execFileSync } from 'node:child_process';
import { corpusManifest } from '../../../server/corpus.ts';

const expected = Buffer.from(JSON.stringify(corpusManifest), 'utf8');
const actual = execFileSync(process.argv[2], { windowsHide: true });
if (!expected.equals(actual)) {
  console.error('the C++ corpus manifest differs from server/corpus.ts');
  process.exit(1);
}
