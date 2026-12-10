#!/usr/bin/env node
// Huginn Protocol — the normative, versioned wire contract for the Huginn network.
// Copyright (C) 2026 Artemii Fedotov (n45037)
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as published
// by the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

import { createHash } from 'node:crypto';
import { readFile, readdir, stat } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import YAML from 'yaml';
import { validateFixtures } from './lib/fixtures.mjs';

const repositoryRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');

function parseArgs(argv) {
  const result = { spec: null, allowUnlisted: false };
  for (let index = 0; index < argv.length; index += 1) {
    const argument = argv[index];
    if (argument === '--spec') {
      result.spec = argv[index + 1];
      index += 1;
    } else if (argument === '--allow-unlisted') {
      result.allowUnlisted = true;
    } else {
      console.error(`Unknown argument: ${argument}`);
      console.error('Usage: node scripts/contract-check.mjs [--spec <directory>] [--allow-unlisted]');
      process.exit(2);
    }
  }
  return result;
}

const args = parseArgs(process.argv.slice(2));
const specRoot = path.resolve(args.spec ?? repositoryRoot);
const problems = [];
const notes = [];

function insideRoot(candidate) {
  const resolved = path.resolve(specRoot, candidate);
  const prefix = specRoot.endsWith(path.sep) ? specRoot : `${specRoot}${path.sep}`;
  return resolved === specRoot || resolved.startsWith(prefix);
}

async function exists(target) {
  try {
    await stat(target);
    return true;
  } catch {
    return false;
  }
}

if (!(await exists(specRoot))) {
  console.error(`Contract check failed: ${specRoot} does not exist.`);
  process.exit(1);
}

let specVersion;
try {
  specVersion = (await readFile(path.join(specRoot, 'SPEC_VERSION'), 'utf8')).trim();
} catch (error) {
  console.error(`Contract check failed: cannot read SPEC_VERSION (${error.message}).`);
  process.exit(1);
}
if (!/^\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?$/.test(specVersion)) {
  problems.push(`SPEC_VERSION: invalid spec version ${JSON.stringify(specVersion)}`);
}

const manifestPath = path.join(specRoot, 'manifest.json');
const manifestPresent = await exists(manifestPath);
if (manifestPresent) {
  let manifest;
  try {
    manifest = JSON.parse(await readFile(manifestPath, 'utf8'));
  } catch (error) {
    problems.push(`manifest.json: invalid JSON (${error.message})`);
  }
  if (manifest) {
    if (manifest.format !== 1) {
      problems.push(`manifest.json: unsupported format ${JSON.stringify(manifest.format)}`);
    }
    if (manifest.spec_version !== specVersion) {
      problems.push(
        `manifest.json: spec_version ${JSON.stringify(manifest.spec_version)} does not match SPEC_VERSION ${specVersion}`,
      );
    }
    const files = manifest.files ?? {};
    for (const [relative, expectedHash] of Object.entries(files)) {
      if (!insideRoot(relative)) {
        problems.push(`manifest.json: file ${relative} escapes the specification root`);
        continue;
      }
      const target = path.join(specRoot, relative);
      if (!(await exists(target))) {
        problems.push(`manifest.json: missing file ${relative}`);
        continue;
      }
      const content = await readFile(target);
      const actualHash = createHash('sha256').update(content).digest('hex');
      if (actualHash !== expectedHash) {
        problems.push(`manifest.json: hash mismatch for ${relative}`);
      }
    }

    if (!args.allowUnlisted) {
      const contractDirectories = ['openapi', 'asyncapi', 'schemas', 'fixtures'];
      const listFiles = async (directory, relativeBase) => {
        const entries = await readdir(directory, { withFileTypes: true });
        const result = [];
        for (const entry of entries.sort((a, b) => a.name.localeCompare(b.name))) {
          const fullPath = path.join(directory, entry.name);
          const relative = path.join(relativeBase, entry.name);
          if (entry.isDirectory()) {
            result.push(...(await listFiles(fullPath, relative)));
          } else if (entry.isFile() && entry.name !== '.DS_Store') {
            result.push(relative);
          }
        }
        return result;
      };
      for (const directory of contractDirectories) {
        const directoryPath = path.join(specRoot, directory);
        if (!(await exists(directoryPath))) {
          continue;
        }
        for (const relative of await listFiles(directoryPath, directory)) {
          if (!(relative in files)) {
            problems.push(`manifest.json: unlisted contract file ${relative}`);
          }
        }
      }
    }
  }
} else {
  notes.push('manifest.json not found; hash verification skipped');
}

const versionSources = [
  ['openapi/nest.v1.yaml', 'yaml', (document) => document?.info?.version],
  ['openapi/flock.v1.yaml', 'yaml', (document) => document?.info?.version],
  ['asyncapi/gateway.v1.yaml', 'yaml', (document) => document?.info?.version],
  ['fixtures/golden/nest/well-known.json', 'json', (document) => document?.spec_version],
  ['fixtures/golden/flock/well-known.json', 'json', (document) => document?.spec_version],
];

for (const [source, kind, read] of versionSources) {
  const target = path.join(specRoot, source);
  let text;
  try {
    text = await readFile(target, 'utf8');
  } catch (error) {
    problems.push(`${source}: cannot read version source (${error.message})`);
    continue;
  }
  let document;
  try {
    document = kind === 'yaml' ? YAML.parse(text) : JSON.parse(text);
  } catch (error) {
    problems.push(`${source}: invalid ${kind.toUpperCase()} (${error.message})`);
    continue;
  }
  const version = read(document);
  if (version !== specVersion) {
    problems.push(
      `${source}: version ${JSON.stringify(version)} does not match SPEC_VERSION ${specVersion}`,
    );
  }
}

const fixtureResult = await validateFixtures({ root: specRoot });
problems.push(...fixtureResult.failures);

if (problems.length > 0) {
  console.error(`Contract check failed (${problems.length} problem(s)):`);
  for (const problem of problems) {
    console.error(`- ${problem}`);
  }
  process.exitCode = 1;
} else {
  for (const note of notes) {
    console.log(`Note: ${note}.`);
  }
  console.log(
    `Contract check passed: spec ${specVersion}, ${fixtureResult.goldenCount} golden, ` +
      `${fixtureResult.invalidCount} invalid, ${fixtureResult.usedSchemas.size} schemas covered` +
      `${manifestPresent ? ', manifest verified' : ''}.`,
  );
}
