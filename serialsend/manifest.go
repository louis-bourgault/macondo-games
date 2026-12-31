package main

import (
	"fmt"
	"hash/crc32"
	"regexp"
	"sort"
	"strconv"
	"strings"
)

const maxManifestEntries = 32
const maxFilenameBytes = 16
const manifestPath = "/.editor-manifest.txt"

var imageNamePattern = regexp.MustCompile(`^[A-Za-z0-9_-][A-Za-z0-9_.-]*$`)
var checksumPattern = regexp.MustCompile(`^[0-9a-f]{8}$`)

type fileEntry struct {
	size int
	crc  string
}

type imageEntry struct {
	width, height int
	crc           string
}

type manifest struct {
	files  map[string]fileEntry
	images map[string]imageEntry
}

func checksum(data []byte) string {
	return fmt.Sprintf("%08x", crc32.ChecksumIEEE(data))
}

func parseManifest(text string) (manifest, error) {
	m := manifest{make(map[string]fileEntry), make(map[string]imageEntry)}
	text = strings.TrimSpace(text)
	if text == "" {
		return m, nil
	}
	lines := strings.Split(text, "\n")
	if strings.TrimSpace(lines[0]) != "v1" {
		return m, fmt.Errorf("unsupported manifest version")
	}
	for _, line := range lines[1:] {
		fields := strings.Split(strings.TrimSuffix(line, "\r"), " ")
		if len(fields) == 4 && fields[0] == "F" && validCodeFileName(fields[1]) && checksumPattern.MatchString(fields[3]) {
			size, err := strconv.Atoi(fields[2])
			if _, exists := m.files[fields[1]]; err != nil || size < 0 || size > maxFileSize || exists {
				return m, fmt.Errorf("invalid file entry %q", line)
			}
			m.files[fields[1]] = fileEntry{size, fields[3]}
		} else if len(fields) == 5 && fields[0] == "I" && len(fields[1]) <= maxFilenameBytes && imageNamePattern.MatchString(fields[1]) && checksumPattern.MatchString(fields[4]) {
			width, werr := strconv.Atoi(fields[2])
			height, herr := strconv.Atoi(fields[3])
			if _, exists := m.images[fields[1]]; werr != nil || herr != nil || width < 1 || width > 240 || height < 1 || height > 240 || exists {
				return m, fmt.Errorf("invalid image entry %q", line)
			}
			m.images[fields[1]] = imageEntry{width, height, fields[4]}
		} else {
			return m, fmt.Errorf("invalid manifest entry %q", line)
		}
	}
	if len(m.files)+len(m.images) > maxManifestEntries {
		return m, fmt.Errorf("manifest exceeds %d entries", maxManifestEntries)
	}
	return m, nil
}

func (m manifest) text() string {
	var lines []string
	for name, file := range m.files {
		lines = append(lines, fmt.Sprintf("F %s %d %s", name, file.size, file.crc))
	}
	for name, image := range m.images {
		lines = append(lines, fmt.Sprintf("I %s %d %d %s", name, image.width, image.height, image.crc))
	}
	sort.Strings(lines)
	return "v1\n" + strings.Join(lines, "\n") + func() string {
		if len(lines) > 0 {
			return "\n"
		}
		return ""
	}()
}
