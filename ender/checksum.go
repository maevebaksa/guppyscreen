// The Ender firmware's wget has no certificate validation. Authenticate the
// small manifest with Go's TLS stack and stream the archive with BusyBox.
package main

import (
    "crypto/x509"
    "crypto/tls"
    _ "embed"
    "fmt"
    "io"
    "log"
    "net/http"
    "time"
)

//go:embed roots.pem
var roots []byte

func main() {
    pool := x509.NewCertPool()
    if !pool.AppendCertsFromPEM(roots) { log.Fatal("No trusted root certificates") }
    client := http.Client{
        Timeout: 30*time.Second,
        Transport: &http.Transport{TLSClientConfig: &tls.Config{RootCAs: pool, MinVersion: tls.VersionTLS12}},
        CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse },
    }
    res, err := client.Get("https://raw.githubusercontent.com/maevebaksa/guppyscreen/ender-build/guppyscreen.sha256")
    if err != nil { log.Fatal(err) }
    defer res.Body.Close()
    if res.StatusCode != 200 { log.Fatal(res.Status) }
    b, err := io.ReadAll(io.LimitReader(res.Body, 128))
    if err != nil || len(b) < 65 { log.Fatal("Incomplete manifest") }
    fmt.Println(string(b[:64]))
}
