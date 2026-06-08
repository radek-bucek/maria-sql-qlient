Name:           maria-sql-qlient
Version:        0.1.0
Release:        1%{?dist}
Summary:        Qt-based query client for MariaDB and MySQL

License:        GPL-2.0-or-later
URL:            https://github.com/radek-bucek/%{name}
Source0:        %{url}/archive/refs/tags/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.16
BuildRequires:  gcc-c++
BuildRequires:  desktop-file-utils
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(Qt6Sql)
BuildRequires:  cmake(Qt6Svg)
BuildRequires:  cmake(Qt6Concurrent)

Requires:       qt6-qtbase-mysql

%description
A Qt 6 desktop query client for MariaDB and MySQL. Features tabbed
connection management, a schema browser, a query editor with debounced
syntax validation, a result grid with PK-based inline editing and
clipboard export, and a per-connection query history with search and
filtering. Not affiliated with or endorsed by MariaDB Foundation,
MariaDB Corporation Ab, or Oracle Corporation.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/%{name}.desktop

%files
%license LICENSE
%{_bindir}/%{name}
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/scalable/apps/%{name}.svg

%changelog
* Sun May 31 2026 Radek Bucek <radek-bucek@users.noreply.github.com> - 0.1.0-1
- Initial release.
