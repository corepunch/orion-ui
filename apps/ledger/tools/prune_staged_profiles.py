"""Remove only superseded bundled Ledger resources, never a private book or source tree."""
from pathlib import Path
import argparse

# Exact paths once shipped by Ledger. Unknown content is not build-owned.
RETIRED_FILES = {
    'ru-2003': ('configuration.xml','configuration.lua','demo.xml','locale/de.xml','locale/en.xml','locale/ru.xml',
                'print/cash-book.html','print/cash-payment-order.html','print/cash-receipt-order.html',
                'print/goods-delivery-note.html','print/invoice.html','print/payment-order.html',
                'print/payroll-payment-statement.html','print/vat-invoice.html'),
    'de-2003': ('configuration.xml','configuration.lua','demo.xml','locale/de.xml','locale/en.xml',
                'print/cash-book.html','print/invoice.html','print/payroll-journal.html','print/receipt.html')
}

def prune(staged_share, source):
    dest = staged_share / 'ledger/configurations'
    # Some developer installations intentionally point their staging tree at source.
    # This legitimate mode has no stale resources. Never mutate through that link.
    if dest.resolve() == source.resolve():
        if any((dest/code).exists() for code in RETIRED_FILES):
            raise ValueError('Refusing to edit a source tree containing retired profiles')
        return
    if any(p.is_symlink() for p in (staged_share, dest.parent, dest)) or not dest.is_dir():
        raise ValueError('Expected an ordinary generated share/ledger/configurations directory')
    stale=[]
    for code, names in RETIRED_FILES.items():
        folder = dest/code
        if folder.is_symlink(): raise ValueError(f'Unexpected staging symlink: {code}')
        if not folder.exists(): continue
        if not folder.is_dir(): raise ValueError(f'Unexpected staging entry: {code}')
        children=list(folder.rglob('*'))
        if any(p.is_symlink() or
               (p.is_dir() and p.relative_to(folder).as_posix() not in ('locale','print')) or
               (not p.is_dir() and (not p.is_file() or p.relative_to(folder).as_posix() not in names))
               for p in children):
            raise ValueError(f'Unexpected files in generated {code}; refusing to remove them')
        stale.append((folder,children))
    for folder,children in stale:
        for path in sorted(children,key=lambda p:len(p.parts),reverse=True):
            path.rmdir() if path.is_dir() else path.unlink()
        folder.rmdir()

if __name__ == '__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('staged_share',type=Path)
    parser.add_argument('source_configurations',type=Path)
    args=parser.parse_args()
    prune(args.staged_share,args.source_configurations)
