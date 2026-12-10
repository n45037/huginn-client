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

import { readFile, readdir } from 'node:fs/promises';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import Ajv2020 from 'ajv/dist/2020.js';
import addFormats from 'ajv-formats';
import YAML from 'yaml';

async function listFiles(directory) {
  const entries = await readdir(directory, { withFileTypes: true });
  const files = [];
  for (const entry of entries.sort((a, b) => a.name.localeCompare(b.name))) {
    const fullPath = path.join(directory, entry.name);
    if (entry.isDirectory()) {
      files.push(...(await listFiles(fullPath)));
    } else if (entry.isFile() && /\.ya?ml$/.test(entry.name)) {
      files.push(fullPath);
    }
  }
  return files;
}

function insideRoot(root, candidate, label) {
  const resolved = path.resolve(root, candidate);
  const prefix = root.endsWith(path.sep) ? root : `${root}${path.sep}`;
  if (resolved !== root && !resolved.startsWith(prefix)) {
    return `${label}: path ${candidate} escapes the specification root`;
  }
  return null;
}

export async function validateFixtures({
  root,
  schemaDirectory = 'schemas',
  manifestFile = 'fixtures/manifest.yaml',
}) {
  const schemaRoot = path.join(root, schemaDirectory);
  const manifestPath = path.join(root, manifestFile);
  const failures = [];
  const usedSchemas = new Set();
  let goldenCount = 0;
  let invalidCount = 0;

  const schemaUris = new Map();
  let schemaFiles = [];
  try {
    schemaFiles = await listFiles(schemaRoot);
  } catch (error) {
    failures.push(`${schemaDirectory}: cannot list schemas (${error.message})`);
  }

  const ajv = new Ajv2020({ allErrors: true, strict: false });
  addFormats(ajv);

  for (const file of schemaFiles) {
    const relative = path.relative(root, file);
    try {
      const schema = YAML.parse(await readFile(file, 'utf8'));
      const uri = pathToFileURL(file).href;
      ajv.addSchema(schema, uri);
      schemaUris.set(relative, uri);
    } catch (error) {
      failures.push(`${relative}: cannot load schema (${error.message})`);
    }
  }

  let manifest;
  try {
    manifest = YAML.parse(await readFile(manifestPath, 'utf8'));
  } catch (error) {
    failures.push(`${manifestFile}: cannot read manifest (${error.message})`);
    return { failures, goldenCount, invalidCount, usedSchemas, schemaCount: schemaUris.size };
  }

  for (const group of manifest.fixtures ?? []) {
    const schemaPath = String(group.schema ?? '');
    const escape = insideRoot(root, schemaPath, manifestFile);
    if (escape) {
      failures.push(escape);
      continue;
    }
    const schemaUri = schemaUris.get(schemaPath);
    if (!schemaUri) {
      failures.push(`${manifestFile}: unknown schema ${schemaPath}`);
      continue;
    }
    usedSchemas.add(schemaPath);

    for (const [kind, files] of [
      ['golden', group.golden ?? []],
      ['invalid', group.invalid ?? []],
    ]) {
      for (const fixturePath of files) {
        const fixtureEscape = insideRoot(root, fixturePath, manifestFile);
        if (fixtureEscape) {
          failures.push(fixtureEscape);
          continue;
        }
        const validate = ajv.getSchema(schemaUri);
        if (!validate) {
          failures.push(`${schemaPath}: schema did not compile`);
          continue;
        }

        let data;
        try {
          data = JSON.parse(await readFile(path.join(root, fixturePath), 'utf8'));
        } catch (error) {
          failures.push(`${fixturePath}: cannot read fixture (${error.message})`);
          continue;
        }

        let actual;
        try {
          actual = validate(data);
        } catch (error) {
          failures.push(`${fixturePath}: validator threw (${error.message})`);
          continue;
        }
        const expected = kind === 'golden';
        if (actual !== expected) {
          const detail = actual
            ? 'validated but must fail'
            : ajv.errorsText(validate.errors, { separator: '\n  ' });
          failures.push(
            `${fixturePath}: expected ${expected ? 'valid' : 'invalid'} against ${schemaPath}\n  ${detail}`,
          );
        }

        if (kind === 'golden') {
          goldenCount += 1;
        } else {
          invalidCount += 1;
        }
      }
    }
  }

  for (const schemaPath of schemaUris.keys()) {
    if (!usedSchemas.has(schemaPath)) {
      failures.push(`${schemaPath}: no fixture in ${manifestFile}`);
    }
  }

  return { failures, goldenCount, invalidCount, usedSchemas, schemaCount: schemaUris.size };
}
