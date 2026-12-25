"""Generate native/UI views and validate company identities from the release contract.

Only read an installed release file relative to this module. Never resolve a
configuration via request input, a financial snapshot, the cwd, or network.
"""
import argparse
import json
from pathlib import Path
import re

HERE = Path(__file__).resolve().parent
REPO_CONTRACT = HERE.parent / 'docs/business-platform-api.json'
CONTRACT = REPO_CONTRACT if REPO_CONTRACT.is_file() else HERE / 'business-platform-api.json'


def read_matrix(path=CONTRACT):
    apps = json.loads(path.read_bytes())['applications']
    result = {}
    for app, field in [('ledger', 'configurations'), ('lodge', 'currencies')]:
        countries, values = apps[app]['countries'], apps[app][field]
        if (not isinstance(countries, list) or not isinstance(values, list) or
                len(countries) != len(values) or not countries):
            raise ValueError('invalid published country support')
        mapping = {}
        for country, value in zip(countries, values):
            if not isinstance(country, str) or not re.fullmatch('[A-Z]{2}', country):
                raise ValueError('invalid country in published matrix')
            pattern = country.lower() + r'-[A-Za-z0-9][A-Za-z0-9_-]*' if app == 'ledger' else '[A-Z]{3}'
            if not isinstance(value, str) or not re.fullmatch(pattern, value) or country in mapping:
                raise ValueError('invalid or duplicate jurisdiction identity')
            mapping[country] = value
        result[app] = mapping
    return result


MATRIX = read_matrix()


def allowed(app, country, configuration=None):
    if not isinstance(country, str) or app not in MATRIX or country not in MATRIX[app]:
        return False
    return app == 'lodge' or configuration == MATRIX[app][country]


def generate(fmt):
    pairs = MATRIX['ledger']
    if fmt == 'lua':
        symbols = ', '.join(country + '=' + json.dumps(code) for country, code in pairs.items())
        return '-- Generated from docs/business-platform-api.json. Do not edit by hand.\nreturn {' + symbols + '}\n'
    checks = ' || '.join('!strcmp(code,' + json.dumps(v) + ')' for v in pairs.values())
    return '/* Generated from docs/business-platform-api.json. */\nstatic bool ledger_request_config(const char *code) {\n  return ' + checks + ';\n}\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('format', choices=('c', 'lua'))
    parser.add_argument('output', type=Path)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    data = generate(args.format)
    if args.check:
        if args.output.read_text() != data:
            raise SystemExit('stale generated jurisdiction list')
    else:
        args.output.parent.mkdir(exist_ok=True, parents=True)
        args.output.write_text(data)
