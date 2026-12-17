# Maintainer: topi <topi@malas.local>
pkgname=corefetch
pkgver=1.0.0
pkgrel=1
pkgdesc="Suckless system info fetch tool written in C"
arch=('x86_64')
url="https://github.com/rwetyu912-stack/corefetch"
license=('MIT')
depends=()
makedepends=('gcc')
optdepends=('hwdata: accurate GPU names from pci.ids')
options=('!debug' '!strip')
source=("$pkgname-$pkgver.tar.gz")
sha256sums=('SKIP')

build() {
  cd "$srcdir/$pkgname-$pkgver"
  make
}

package() {
  cd "$srcdir/$pkgname-$pkgver"
  install -Dm755 corefetch "$pkgdir/usr/bin/corefetch"
  if [[ -f LICENSE ]]; then
    install -Dm644 LICENSE "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
  fi
}
