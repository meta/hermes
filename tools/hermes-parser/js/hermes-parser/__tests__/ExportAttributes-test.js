/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 *
 * @flow strict-local
 * @format
 */

'use strict';

import {parse} from '../__test_utils__/parse';

describe('Export attributes', () => {
  const code = `
    export * from 'a' with {type: 'json'};
    export * as b from 'c' with {type: 'json'};
    export {d} from 'e' with {'type': 'json'};
    export {f} from 'g' with {};
    export {h} from 'i';
  `;

  // The type of each export, and the types and values of its attributes.
  function summarize(body: ReadonlyArray<$FlowFixMe>) {
    return body.map(node => [
      node.type,
      'attributes' in node
        ? node.attributes.map(a => [a.type, a.key.type, a.value.value])
        : 'none',
    ]);
  }

  test('ESTree', () => {
    expect(summarize(parse(code).body)).toEqual([
      ['ExportAllDeclaration', [['ImportAttribute', 'Identifier', 'json']]],
      ['ExportAllDeclaration', [['ImportAttribute', 'Identifier', 'json']]],
      ['ExportNamedDeclaration', [['ImportAttribute', 'Literal', 'json']]],
      ['ExportNamedDeclaration', 'none'],
      ['ExportNamedDeclaration', 'none'],
    ]);
  });

  test('Babel', () => {
    const file: $FlowFixMe = parse(code, {babel: true});
    expect(summarize(file.program.body)).toEqual([
      ['ExportAllDeclaration', [['ImportAttribute', 'Identifier', 'json']]],
      ['ExportNamedDeclaration', [['ImportAttribute', 'Identifier', 'json']]],
      [
        'ExportNamedDeclaration',
        [['ImportAttribute', 'StringLiteral', 'json']],
      ],
      ['ExportNamedDeclaration', 'none'],
      ['ExportNamedDeclaration', 'none'],
    ]);
  });
});
