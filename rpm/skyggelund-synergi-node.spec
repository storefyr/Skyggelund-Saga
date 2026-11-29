# ============================================================================
# RPM-spec til synergi-node PoC (Skyggelund Saga)
# Bygges med Sailfish SDK (mb2/sfdk) eller generisk rpmbuild — ligesom
# Fastgrundr. Kilde-tarball laves af tools/build_rpm.sh (git archive).
# ============================================================================

%define debug_package %{nil}

Name:           skyggelund-synergi-node
Version:        0.1.0
Release:        1
Summary:        Synergi-node PoC for Skyggelund Saga (rolle-synergi over sync)
License:        GPL-3.0-or-later
URL:            https://github.com/storefyr/Skyggelund-Saga
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.16
BuildRequires:  make
BuildRequires:  gcc-c++
BuildRequires:  pkgconfig(sdl2)

%description
Proof-of-concept for rolle-synergien i Skyggelund Saga: en delt "synergi-node"
(locked -> lit -> grown), hvor Mørk Magi tænder noden, og Natur-rangeren først
kan få den til at gro, når den er tændt. Software-rendering (SDL_Surface/wl_shm)
og tilstandssynkronisering over TCP (loopback på én enhed, LAN mellem to).
Kør: synergi_node --selftest | --host [bind] [port] | --join <addr> <port>

%prep
%setup -q -n %{name}-%{version}

%build
cmake -S synergi-node -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel

%install
DESTDIR=%{buildroot} cmake --install build --prefix /usr
install -D -m 0644 packaging/skyggelund-synergi-node.desktop \
    %{buildroot}%{_datadir}/applications/skyggelund-synergi-node.desktop
install -D -m 0644 packaging/skyggelund-synergi-node.svg \
    %{buildroot}%{_datadir}/icons/hicolor/scalable/apps/skyggelund-synergi-node.svg

%files
%license LICENSE
%{_bindir}/synergi_node
%{_datadir}/applications/skyggelund-synergi-node.desktop
%{_datadir}/icons/hicolor/scalable/apps/skyggelund-synergi-node.svg
