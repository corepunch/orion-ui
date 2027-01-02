"""Read and write character XML fixtures using only the standard library."""
from xml.etree import ElementTree as ET


def _number(value):
    return float(value) if any(char in value for char in '.eE') else int(value)


def _read(node):
    kind = node.get('type')
    if kind is None:
        return {child.tag: _read(child) for child in node}
    if kind == 'array':
        return [_read(child) for child in node]
    if kind == 'vector':
        return [_number(part) for part in (node.text or '').split()]
    if kind == 'number':
        return _number(node.text.strip())
    if kind == 'bool':
        return node.text.strip() == 'true'
    if kind == 'null':
        return None
    if kind == 'string':
        return node.text or ''
    raise ValueError(f'Unsupported character XML type {kind!r}')


def read_spec(path):
    root = ET.parse(path).getroot()
    if root.tag != 'character':
        raise ValueError(f'Expected a character document at {path}')
    return _read(root)


def _write(node, value):
    if isinstance(value, dict):
        for key, child in value.items():
            _write(ET.SubElement(node, key), child)
    elif isinstance(value, (list, tuple)):
        node.set('type', 'array')
        for child in value:
            _write(ET.SubElement(node, 'item'), child)
    elif value is None:
        node.set('type', 'null')
    elif isinstance(value, bool):
        node.set('type', 'bool')
        node.text = 'true' if value else 'false'
    elif isinstance(value, (int, float)):
        node.set('type', 'number')
        node.text = str(value)
    elif isinstance(value, str):
        node.set('type', 'string')
        node.text = value
    else:
        raise TypeError(f'Unsupported character XML value {value!r}')


def write_spec(path, spec):
    root = ET.Element('character')
    _write(root, spec)
    ET.indent(root, space='  ')
    ET.ElementTree(root).write(path, encoding='utf-8', xml_declaration=True)
