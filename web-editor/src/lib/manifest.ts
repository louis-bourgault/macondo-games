export const MAX_MANIFEST_ENTRIES = 32;
export const MAX_FILENAME_BYTES = 16;
export const MANIFEST_PATH = '/.editor-manifest.txt';

export type Manifest = {
	files: Map<string, { size: number; crc32: string }>;
	images: Map<string, { width: number; height: number; crc32: string }>;
};

export function emptyManifest(): Manifest {
	return { files: new Map(), images: new Map() };
}

export function validImageName(name: string): boolean {
	return name.length <= MAX_FILENAME_BYTES && /^[A-Za-z0-9_-][A-Za-z0-9_.-]*$/.test(name);
}

export function crc32(bytes: Uint8Array): string {
	let crc = 0xffffffff;
	for (const byte of bytes) {
		crc ^= byte;
		for (let bit = 0; bit < 8; bit++) {
			crc = (crc >>> 1) ^ (crc & 1 ? 0xedb88320 : 0);
		}
	}
	return ((crc ^ 0xffffffff) >>> 0).toString(16).padStart(8, '0');
}

export function parseManifest(text: string): Manifest {
	const manifest = emptyManifest();
	if (!text.trim()) return manifest;
	const lines = text.trim().split(/\r?\n/);
	if (lines.shift() !== 'v1') throw new Error('Unsupported device manifest version.');
	for (const line of lines) {
		const fields = line.split(' ');
		const [kind, name] = fields;
		const checksum = fields[fields.length - 1];
		if (!/^[0-9a-f]{8}$/.test(checksum)) throw new Error('Invalid manifest checksum.');
		if (kind === 'F' && fields.length === 4 &&
			/^[A-Za-z_][A-Za-z0-9_]*\.py$/.test(name) && name.length <= MAX_FILENAME_BYTES &&
			/^\d+$/.test(fields[2]) && Number(fields[2]) <= 16384 && !manifest.files.has(name)) {
			manifest.files.set(name, { size: Number(fields[2]), crc32: checksum });
		} else if (kind === 'I' && fields.length === 5 && validImageName(name) &&
			/^\d+$/.test(fields[2]) && /^\d+$/.test(fields[3]) &&
			Number(fields[2]) >= 1 && Number(fields[2]) <= 240 &&
			Number(fields[3]) >= 1 && Number(fields[3]) <= 240 && !manifest.images.has(name)) {
			manifest.images.set(name, { width: Number(fields[2]), height: Number(fields[3]), crc32: checksum });
		} else {
			throw new Error('Invalid or duplicate manifest entry.');
		}
	}
	validateManifestCount(manifest);
	return manifest;
}

export function validateManifestCount(manifest: Manifest) {
	if (manifest.files.size + manifest.images.size > MAX_MANIFEST_ENTRIES) {
		throw new Error(`A maximum of ${MAX_MANIFEST_ENTRIES} files and images is allowed.`);
	}
}

export function serializeManifest(manifest: Manifest): string {
	validateManifestCount(manifest);
	const lines = ['v1'];
	for (const [name, file] of [...manifest.files].sort(([a], [b]) => a < b ? -1 : a > b ? 1 : 0)) {
		lines.push(`F ${name} ${file.size} ${file.crc32}`);
	}
	for (const [name, image] of [...manifest.images].sort(([a], [b]) => a < b ? -1 : a > b ? 1 : 0)) {
		lines.push(`I ${name} ${image.width} ${image.height} ${image.crc32}`);
	}
	return lines.join('\n') + '\n';
}
