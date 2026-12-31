#!/bin/sh
# Build a disposable, populated Git Client screenshot fixture.
#
# Usage: fixture.sh EMPTY_DIRECTORY
# The directory may be new or already empty. Existing contents are never removed.
set -eu

if [ "$#" -ne 1 ]; then
  echo "usage: $0 EMPTY_DIRECTORY" >&2
  exit 2
fi

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
repo_root=$(CDPATH= cd -- "$script_dir/../../.." && pwd -P)
demo="$repo_root/docs/gitclient/tools/make_site_demo.sh"
destination=$1

if [ -e "$destination" ] && [ ! -d "$destination" ]; then
  echo "destination exists and is not a directory: $destination" >&2
  exit 1
fi
if [ -L "$destination" ]; then
  echo "destination must not be a symbolic link: $destination" >&2
  exit 1
fi
mkdir -p "$destination"
destination=$(CDPATH= cd -- "$destination" && pwd -P)
if [ -n "$(find "$destination" -mindepth 1 -maxdepth 1 -print -quit)" ]; then
  echo "destination must be empty; refusing to overwrite: $destination" >&2
  exit 1
fi

unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_OBJECT_DIRECTORY GIT_ALTERNATE_OBJECT_DIRECTORIES
export GIT_ALLOW_PROTOCOL=file GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 GIT_TERMINAL_PROMPT=0
sh "$demo" "$destination"
repo="$destination/work/api-gateway"
if [ ! -d "$repo/.git" ]; then
  echo "demo generator did not create the api-gateway repository" >&2
  exit 1
fi

cat > "$repo/internal/router/request_id.go" <<'EOF'
package router

import (
	"crypto/rand"
	"encoding/hex"
	"net/http"
)

const requestIDHeader = "X-Request-ID"

// WithRequestID assigns a traceable ID before a request reaches the router.
func WithRequestID(next http.Handler) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		id := r.Header.Get(requestIDHeader)
		if id == "" {
			var raw [16]byte
			if _, err := rand.Read(raw[:]); err != nil {
				http.Error(w, "request id unavailable", http.StatusInternalServerError)
				return
			}
			id = hex.EncodeToString(raw[:])
		}
		w.Header().Set(requestIDHeader, id)
		next.ServeHTTP(w, r)
	})
}
EOF

git -C "$repo" add -- internal/router/request_id.go
GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 \
GIT_AUTHOR_NAME="Priya Raman" GIT_AUTHOR_EMAIL="priya@northwind.dev" \
GIT_COMMITTER_NAME="Priya Raman" GIT_COMMITTER_EMAIL="priya@northwind.dev" \
  git -C "$repo" commit -q -m "Add request correlation middleware" -- internal/router/request_id.go

cat > "$repo/cmd/gateway/main.go" <<'EOF'
package main

import (
	"context"
	"log"
	"net/http"
	"os"
	"os/signal"
	"syscall"
	"time"

	"northwind.dev/api-gateway/internal/router"
)

func main() {
	server := &http.Server{
		Addr:              ":8080",
		Handler:           router.Logged(router.New()),
		ReadHeaderTimeout: 5 * time.Second,
		IdleTimeout:       60 * time.Second,
	}
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	go func() {
		<-ctx.Done()
		shutdown, cancel := context.WithTimeout(context.Background(), 10*time.Second)
		defer cancel()
		if err := server.Shutdown(shutdown); err != nil {
			log.Printf("shutdown: %v", err)
		}
	}()
	log.Printf("gateway listening on %s", server.Addr)
	if err := server.ListenAndServe(); err != nil && err != http.ErrServerClosed {
		log.Fatal(err)
	}
}
EOF
git -C "$repo" add -- cmd/gateway/main.go

echo "fixture ready: $destination"
