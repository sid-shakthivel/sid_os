class Autoconf265 < Formula
  desc "Automatic configure script builder (2.65)"
  homepage "https://www.gnu.org/software/autoconf"
  url "https://ftp.gnu.org/gnu/autoconf/autoconf-2.65.tar.gz"

  depends_on "m4"

  def install
    # Fix for modern Perl (5.26+): "Unescaped left brace in regex is illegal"
    # This patches the outdated regex syntax inside autom4te.in before compiling
    system "perl", "-pi", "-e", 's/\\\\\$\{/\\\\\$\\{/g', "bin/autom4te.in"

    system "./configure", "--prefix=#{prefix}"
    system "make", "install"
  end
end
