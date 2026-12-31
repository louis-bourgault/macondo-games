package main

//a little vibe coded utility to send over serial. put your python files in the send/ directory and run this
//pretty sure this only works on macos rn

import (
	"bytes"
	"encoding/base64"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"go.bug.st/serial"
)

const (
	baudRate       = 115200
	chunkSize      = 90
	maxFileSize    = 16 * 1024
	readTimeout    = 100 * time.Millisecond
	startupTimeout = 30 * time.Second
	commandTimeout = 15 * time.Second
)

type repl struct {
	port        serial.Port
	nextCommand uint64
}

func main() {
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, "serialsend:", err)
		os.Exit(1)
	}
}

func run() error {
	if len(os.Args) > 3 {
		return fmt.Errorf("usage: %s [serial-port] [directory]", filepath.Base(os.Args[0]))
	}

	portName := ""
	if len(os.Args) >= 2 {
		portName = os.Args[1]
	} else {
		var err error
		portName, err = findDevicePort()
		if err != nil {
			return err
		}
	}

	dir := "./send"
	if len(os.Args) == 3 {
		dir = os.Args[2]
	}

	mode := &serial.Mode{BaudRate: baudRate}
	port, err := serial.Open(portName, mode)
	if err != nil {
		return fmt.Errorf("open serial port %q: %w", portName, err)
	}
	defer port.Close()
	if err := port.SetReadTimeout(readTimeout); err != nil {
		return fmt.Errorf("set serial read timeout: %w", err)
	}
	// Interrupt any running game or partially entered REPL command before
	// waiting for a clean prompt. A carriage return can execute stale input.
	if _, err := port.Write([]byte{0x03}); err != nil {
		return fmt.Errorf("interrupt game and request REPL prompt: %w", err)
	}

	fmt.Printf("Connected to %s; waiting for MicroPython prompt...\n", portName)
	device := repl{port: port}
	if _, err := device.readPrompt(startupTimeout); err != nil {
		return fmt.Errorf("wait for REPL prompt: %w", err)
	}
	if _, err := device.command("import ferret"); err != nil {
		return fmt.Errorf("import ferret: %w", err)
	}

	entries, err := os.ReadDir(dir)
	if err != nil {
		return fmt.Errorf("read directory %q: %w", dir, err)
	}

	localFiles := make(map[string][]byte)
	for _, entry := range entries {
		if entry.IsDir() || !strings.HasSuffix(entry.Name(), ".py") {
			continue
		}
		if !validCodeFileName(entry.Name()) {
			return fmt.Errorf("invalid Python filename %q", entry.Name())
		}

		path := filepath.Join(dir, entry.Name())
		data, err := os.ReadFile(path)
		if err != nil {
			return fmt.Errorf("read %q: %w", path, err)
		}
		if len(data) > maxFileSize {
			return fmt.Errorf("%q exceeds the %d-byte device limit", path, maxFileSize)
		}
		localFiles[entry.Name()] = data
	}

	manifest, err := device.fileManifest()
	if err != nil {
		return fmt.Errorf("read device manifest: %w", err)
	}
	previous := manifest.files
	manifest.files = make(map[string]fileEntry)
	uploads := make(map[string][]byte)
	for name, data := range localFiles {
		entry := fileEntry{len(data), checksum(data)}
		manifest.files[name] = entry
		if old, ok := previous[name]; !ok || old != entry {
			uploads[name] = data
		}
	}
	if len(manifest.files)+len(manifest.images) > maxManifestEntries {
		return fmt.Errorf("a maximum of %d files and images is allowed", maxManifestEntries)
	}
	changed := len(uploads) > 0
	for name := range previous {
		if _, wanted := localFiles[name]; wanted {
			continue
		}
		if _, err := device.command(fmt.Sprintf("ferret.file_delete(%s)", strconv.Quote(name))); err != nil {
			return fmt.Errorf("delete stale device file %q: %w", name, err)
		}
		changed = true
	}
	for name, data := range uploads {
		if err := device.sendFile(name, data); err != nil {
			return fmt.Errorf("send %q: %w", name, err)
		}
	}
	if changed {
		if err := device.sendFile(manifestPath, []byte(manifest.text())); err != nil {
			return fmt.Errorf("publish manifest: %w", err)
		}
	}
	if _, err := device.command("ferret.restart()"); err != nil {
		return fmt.Errorf("restart game: %w", err)
	}

	if len(localFiles) == 0 {
		fmt.Printf("No .py files found in %s\n", dir)
	} else {
		fmt.Printf("Synced %d file(s).\n", len(localFiles))
	}
	return nil
}

func validCodeFileName(name string) bool {
	if !strings.HasSuffix(name, ".py") || len(name) <= len(".py") || len(name) > maxFilenameBytes {
		return false
	}
	for i, c := range name[:len(name)-len(".py")] {
		if !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (i > 0 && c >= '0' && c <= '9')) {
			return false
		}
	}
	return true
}

func findDevicePort() (string, error) {
	ports, err := serial.GetPortsList()
	if err != nil {
		return "", fmt.Errorf("list serial ports: %w", err)
	}
	fmt.Println("Available serial ports:")
	for _, port := range ports {
		fmt.Println(" ", port)
	}

	for _, port := range ports {
		if strings.HasPrefix(port, "/dev/cu.usbmodem") {
			return port, nil
		}
	}
	return "", fmt.Errorf("no /dev/cu.usbmodem port found; pass the port as the first argument")
}

func (r *repl) command(command string) (string, error) {
	r.nextCommand++
	marker := fmt.Sprintf("__SERIALSEND_%d__", r.nextCommand)
	line := []byte(command + "; print(" + strconv.Quote(marker) + ")\r")
	n, err := r.port.Write(line)
	if err != nil {
		return "", fmt.Errorf("write REPL command: %w", err)
	}
	if n != len(line) {
		return "", fmt.Errorf("short write to serial port: sent %d of %d bytes", n, len(line))
	}
	if err := r.port.Drain(); err != nil {
		return "", fmt.Errorf("flush REPL command: %w", err)
	}
	deadline := time.Now().Add(commandTimeout)
	var output strings.Builder
	for time.Now().Before(deadline) {
		remaining := time.Until(deadline)
		part, err := r.readPrompt(remaining)
		output.WriteString(part)
		if err != nil {
			return output.String(), err
		}
		response := output.String()
		if strings.Contains(response, "Traceback") {
			return response, fmt.Errorf("device returned an exception:\n%s", strings.TrimSpace(response))
		}
		if hasOutputLine(response, marker) {
			return response, nil
		}
	}
	return output.String(), fmt.Errorf("timed out waiting for command marker %s", marker)
}

func hasOutputLine(output, expected string) bool {
	for _, line := range strings.Split(output, "\n") {
		if strings.TrimSpace(line) == expected {
			return true
		}
	}
	return false
}

func (r *repl) readPrompt(timeout time.Duration) (string, error) {
	deadline := time.Now().Add(timeout)
	var output bytes.Buffer
	buffer := make([]byte, 256)
	for time.Now().Before(deadline) {
		n, err := r.port.Read(buffer)
		if err != nil {
			return output.String(), err
		}
		if n > 0 {
			output.Write(buffer[:n])
			if bytes.HasSuffix(output.Bytes(), []byte(">>> ")) {
				result := output.String()
				return strings.TrimSuffix(result, ">>> "), nil
			}
		}
	}
	return output.String(), fmt.Errorf("timed out waiting for REPL prompt")
}

func (r *repl) integerCommand(command string) (int, error) {
	output, err := r.command(command)
	if err != nil {
		return 0, err
	}

	lines := strings.Split(output, "\n")
	for i := len(lines) - 1; i >= 0; i-- {
		value, err := strconv.Atoi(strings.TrimSpace(lines[i]))
		if err == nil {
			return value, nil
		}
	}
	return 0, fmt.Errorf("could not read integer result from REPL:\n%s", strings.TrimSpace(output))
}

// fileManifest reads the editor's shared text manifest. Markers distinguish
// the returned text from the command echoed by the REPL.
func (r *repl) fileManifest() (manifest, error) {
	const begin = "__SERIALSEND_MANIFEST_BEGIN__"
	const end = "__SERIALSEND_MANIFEST_END__"
	output, err := r.command(fmt.Sprintf("print(%s); print(ferret.file_manifest(), end=''); print(%s)", strconv.Quote(begin), strconv.Quote(end)))
	if err != nil {
		return manifest{}, err
	}
	start := strings.LastIndex(output, begin)
	finish := strings.LastIndex(output, end)
	if start < 0 || finish < start {
		return manifest{}, fmt.Errorf("unreadable manifest response: %q", output)
	}
	return parseManifest(output[start+len(begin) : finish])
}

func (r *repl) sendFile(name string, data []byte) (resultErr error) {
	filename := strconv.Quote(name)
	begin := fmt.Sprintf("print(ferret.file_begin(%s, %d))", filename, len(data))
	uploadID, err := r.integerCommand(begin)
	if err != nil {
		return fmt.Errorf("begin upload: %w", err)
	}

	finished := false
	defer func() {
		if !finished {
			_, cancelErr := r.command(fmt.Sprintf("ferret.file_cancel(%d)", uploadID))
			if cancelErr != nil {
				resultErr = fmt.Errorf("%w (also failed to cancel upload %d: %v)", resultErr, uploadID, cancelErr)
			}
		}
	}()

	fmt.Printf("Sending %s (%d bytes)...\n", name, len(data))
	offset := 0
	for start := 0; start < len(data); start += chunkSize {
		end := start + chunkSize
		if end > len(data) {
			end = len(data)
		}
		encoded := base64.StdEncoding.EncodeToString(data[start:end])
		command := fmt.Sprintf(
			"print(ferret.file_write(%d, %d, b\"%s\"))",
			uploadID, offset, encoded,
		)
		written, err := r.integerCommand(command)
		if err != nil {
			return fmt.Errorf("write at decoded offset %d: %w", offset, err)
		}
		expected := end - start
		if written != expected {
			return fmt.Errorf("write at decoded offset %d returned %d bytes; expected %d", offset, written, expected)
		}
		offset += written
	}

	if _, err := r.command(fmt.Sprintf("ferret.file_end(%d)", uploadID)); err != nil {
		return fmt.Errorf("finish upload: %w", err)
	}
	finished = true
	return nil
}
