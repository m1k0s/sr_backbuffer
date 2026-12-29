# Mono on a current glibc, for check.sh --remote: Debian's own lacks a method of Span that Unity's has,
# and Mono's image is of a Debian older than the libraries need.
FROM mono:6.12 AS mono
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends libgssapi-krb5-2 && rm -rf /var/lib/apt/lists/*
COPY --from=mono /usr/bin/mono-sgen /usr/bin/mono
COPY --from=mono /usr/lib/mono /usr/lib/mono
COPY --from=mono /usr/lib/libmono-native.so* /usr/lib/
COPY --from=mono /etc/mono /etc/mono
