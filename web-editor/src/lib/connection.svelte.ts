import type { ProjectData, ImageFile } from './types';
import {
	crc32, MANIFEST_PATH, MAX_FILENAME_BYTES, MAX_MANIFEST_ENTRIES, parseManifest, serializeManifest, validImageName,
	validateManifestCount, type Manifest
} from './manifest';

const MAX_IMAGE_WIDTH = 240;
const MAX_IMAGE_HEIGHT = 240;
const MAX_CODE_FILE_BYTES = 16 * 1024;
const CODE_FILE_NAME = /^[A-Za-z_][A-Za-z0-9_]*\.py$/;

export function isValidCodeFileName(name: string): boolean {
	return name.length <= MAX_FILENAME_BYTES && CODE_FILE_NAME.test(name);
}

export class WebSerialConnection {
	public port: any;
	public reader: any;
	public writer: any;
	public keepreading = false;
	public readableStreamClosed: any;
	public writableStreamClosed: any;
	public connected = $state(false);
	public output = $state('');
	private attached = false;

	private delay(ms: number) {
		return new Promise((resolve) => setTimeout(resolve, ms));
	}

	private async waitForOutputSince(
		needle: string,
		startLen: number,
		timeoutMs = 5000
	): Promise<void> {
		const deadline = Date.now() + timeoutMs;
		while (Date.now() < deadline) {
			if (this.output.slice(startLen).includes(needle)) return;
			await this.delay(10);
		}
		throw new Error(`timeout waiting for ${needle}`);
	}

	private async pasteAndRun(source: string): Promise<string> {
		// Do not rely on a fixed delay here. A payload sent before Ctrl-E has
		// actually reached the device is interpreted by the friendly REPL.
		const pasteStart = this.output.length;
		await this.controlE();
		await this.waitForOutputSince('=== ', pasteStart);

		// Take the checkpoint before Ctrl-D: a quick device can print the prompt
		// before the next await gets to inspect output.
		const responseStart = this.output.length;
		await this.sendText(source);
		await this.controlD();
		await this.waitForOutputSince('>>> ', responseStart);
		const response = this.output.slice(responseStart);
		if (response.includes('Traceback (most recent call last):')) {
			throw new Error(`device rejected paste:\n${response}`);
		}
		return response;
	}

	private async attachPort(port: any) {
		if (this.attached && this.port === port) {
			this.connected = true;
			return;
		}

		this.port = port;
		if (this.port.readable?.locked || this.port.writable?.locked) {
			this.log('\n--- Port already in use ---\n');
			return;
		}
		const textDecoder = new TextDecoderStream();
		this.readableStreamClosed = this.port.readable.pipeTo(textDecoder.writable);
		this.reader = textDecoder.readable.getReader();

		const textEncoder = new TextEncoderStream();
		this.writableStreamClosed = textEncoder.readable.pipeTo(this.port.writable);
		this.writer = textEncoder.writable.getWriter();

		this.keepreading = true;
		void this.readLoop();
		this.connected = true;
		this.attached = true;
	}

	private validateImages(imgs: ImageFile[]) {
		const names = new Set<string>();
		for (const img of imgs) {
			if (
				!img.name ||
				!validImageName(img.name)
			) {
				throw new Error(`Image name "${img.name}" is invalid.`);
			}
			if (names.has(img.name)) {
				throw new Error(`Image name "${img.name}" is duplicated.`);
			}
			names.add(img.name);
			if (
				!Number.isInteger(img.width) ||
				!Number.isInteger(img.height) ||
				img.width < 1 ||
				img.height < 1 ||
				img.width > MAX_IMAGE_WIDTH ||
				img.height > MAX_IMAGE_HEIGHT
			) {
				throw new Error(
					`Image "${img.name}" must have integer dimensions from 1×1 to ${MAX_IMAGE_WIDTH}×${MAX_IMAGE_HEIGHT}.`
				);
			}

			const expectedBytes = img.width * img.height * 2;
			const expectedBase64Length = 4 * Math.ceil(expectedBytes / 3);
			if (typeof img.content !== 'string' || img.content.length !== expectedBase64Length) {
				throw new Error(`Image "${img.name}" data does not match its dimensions.`);
			}
			try {
				if (atob(img.content).length !== expectedBytes) {
					throw new Error('decoded size mismatch');
				}
			} catch {
				throw new Error(`Image "${img.name}" contains invalid base64 data.`);
			}
		}
	}

	private validateCodeFiles(projectData: ProjectData) {
		this.validateProjectCount(projectData);
		const names = new Set<string>();
		for (const file of projectData.codeFiles) {
			if (!isValidCodeFileName(file.name)) {
				throw new Error(
					`Code file name "${file.name}" is invalid. Use a Python identifier ending in .py.`
				);
			}
			if (names.has(file.name)) {
				throw new Error(`Code file name "${file.name}" is duplicated.`);
			}
			names.add(file.name);
			if (new TextEncoder().encode(file.content).length > MAX_CODE_FILE_BYTES) {
				throw new Error(`Code file "${file.name}" exceeds the 16 KiB device limit.`);
			}
		}
		if (!names.has('main.py')) {
			throw new Error('The project must contain main.py.');
		}
	}

	private validateProjectCount(projectData: ProjectData) {
		if (projectData.codeFiles.length + projectData.images.length > MAX_MANIFEST_ENTRIES) {
			throw new Error(`A maximum of ${MAX_MANIFEST_ENTRIES} files and images is allowed.`);
		}
	}

	private bytesToBase64(bytes: Uint8Array): string {
		let binary = '';
		for (const byte of bytes) binary += String.fromCharCode(byte);
		return btoa(binary);
	}

	private base64ToBytes(base64: string): Uint8Array {
		const binary = atob(base64);
		const bytes = new Uint8Array(binary.length);
		for (let i = 0; i < binary.length; i++) bytes[i] = binary.charCodeAt(i);
		return bytes;
	}

	private async fileIntegerCall(call: string, operation: string): Promise<number> {
		const marker = '__FERRET_FILE_RESULT__';
		const response = await this.pasteAndRun(`import ferret\nprint("${marker}", ${call})\n`);
		const match = response.slice(response.lastIndexOf(marker)).match(
			new RegExp(`${marker}\\s+(-?\\d+)`)
		);
		if (!match) throw new Error(`device returned no ${operation} result`);
		return Number(match[1]);
	}

	private async getDeviceManifest(): Promise<Manifest> {
		const begin = '__FERRET_MANIFEST_BEGIN__';
		const end = '__FERRET_MANIFEST_END__';
		const response = await this.pasteAndRun(
			`import ferret\nprint("${begin}")\nprint(ferret.file_manifest(), end="")\nprint("${end}")\n`
		);
		const start = response.lastIndexOf(begin);
		const finish = response.lastIndexOf(end);
		if (start < 0 || finish < start) throw new Error('Device returned an unreadable manifest.');
		return parseManifest(response.slice(start + begin.length, finish));
	}

	private async publishManifest(manifest: Manifest) {
		const bytes = new TextEncoder().encode(serializeManifest(manifest));
		await this.uploadBytesToDevice(MANIFEST_PATH, bytes, 'manifest');
	}

	private async syncCodeFiles(projectData: ProjectData) {
		this.validateCodeFiles(projectData);
		await this.controlC();
		await this.delay(100);
		await this.controlC();
		await this.delay(100);
		const manifest = await this.getDeviceManifest();
		const previous = manifest.files;
		manifest.files = new Map();
		const uploads: typeof projectData.codeFiles = [];
		for (const file of projectData.codeFiles) {
			const bytes = new TextEncoder().encode(file.content);
			const entry = { size: bytes.length, crc32: crc32(bytes) };
			manifest.files.set(file.name, entry);
			const old = previous.get(file.name);
			if (!old || old.size !== entry.size || old.crc32 !== entry.crc32) uploads.push(file);
		}
		validateManifestCount(manifest);
		const deletions = [...previous.keys()].filter((name) => !manifest.files.has(name));
		if (!uploads.length && !deletions.length) return;
		// Delete first so replacing an asset also works at the combined limit.
		for (const name of deletions) {
			await this.pasteAndRun(`import ferret\nferret.file_delete(${JSON.stringify(name)})\n`);
		}
		for (const file of uploads) await this.writeFileToDevice(file.name, file.content);
		await this.publishManifest(manifest);
	}

	public async syncImages(projectData: ProjectData) {
		this.validateProjectCount(projectData);
		const imgs = projectData.images;
		this.validateImages(imgs);
		await this.controlC();
		await this.delay(100);
		await this.controlC();
		await this.delay(100);
		const manifest = await this.getDeviceManifest();
		const uploads: ImageFile[] = [];
		for (const img of imgs) {
			const entry = {
				width: img.width, height: img.height, crc32: crc32(this.base64ToBytes(img.content))
			};
			const old = manifest.images.get(img.name);
			if (!old || old.width !== entry.width || old.height !== entry.height || old.crc32 !== entry.crc32) {
				uploads.push(img);
			}
			manifest.images.set(img.name, entry);
		}
		validateManifestCount(manifest);
		if (!uploads.length) return;
		for (const img of uploads) {
			await this.uploadBytesToDevice(`/img/${img.name}`, this.base64ToBytes(img.content), `image "${img.name}"`);
		}
		await this.publishManifest(manifest);
	}

	public init = async () => {
		// Don't auto-open any port — the user must click Connect to get the
		// port selector. Auto-opening a previously-granted port would set
		// connected=true and make connect() early-return without showing
		// the selector.
	};

	public connect = async () => {
		const serial = (navigator as Navigator & { serial?: any }).serial;
		if (!serial) {
			alert('Web Serial API not supported. Use Chrome or Edge over HTTPS (or localhost).');
			return;
		}
		if (this.connected && this.port) {
			return;
		}
		try {
			this.port = await serial.requestPort();
			await this.port.open({ baudRate: 115200 });
			await this.attachPort(this.port);
			this.log('Connected to serial port.\n');
		} catch (err: any) {
			if (err.name !== 'NotFoundError') {
				this.log(`\n--- Connection error: ${err.message} ---\n`);
			}
		}
	};

	public controlD = async () => {
		await this.sendText('\x04');
	};

	public controlC = async () => {
		await this.sendText('\x03');
	};

	public controlE = async () => {
		await this.sendText('\x05');
	};

	public controlB = async () => {
		await this.sendText('\x02');
	};

	public sendText = async (text: string) => {
		if (!this.writer) {
			this.log('\n--- Not connected: writer is not available ---\n');
			return;
		}
		await this.writer.write(text);
	};

	public runScript = async (script: string) => {
		await this.controlC();
		await this.delay(100);
		await this.controlC();
		await this.delay(100);
		await this.pasteAndRun(
			'import gc\n' +
				'for _n in list(globals()):\n' +
				'    if not _n.startswith("_") and _n != "gc":\n' +
				'        try:\n' +
				'            del globals()[_n]\n' +
				'        except:\n' +
				'            pass\n' +
				'gc.collect()\n' +
				'\n' +
				script +
				'\n'
		); //RUN the garbage colelctor; avoids out of memory issues.
	};

	public saveProjectToDevice = async (projectData: ProjectData) => {
		await this.syncCodeFiles(projectData);
		await this.pasteAndRun(`import ferret\nferret.restart()\n`);
	};

	public writeFileToDevice = async (filename: string, content: string) => {
		if (!isValidCodeFileName(filename)) {
			throw new Error(`Code file name "${filename}" is invalid.`);
		}
		// Encode UTF-8 bytes rather than interpolating source into a Python
		// literal. This preserves arbitrary quotes, backslashes and Unicode.
		const bytes = new TextEncoder().encode(content);
		if (bytes.length > MAX_CODE_FILE_BYTES) {
			throw new Error(`Code file "${filename}" exceeds the 16 KiB device limit.`);
		}
		await this.uploadBytesToDevice(filename, bytes, `code file "${filename}"`);
	};

	private async uploadBytesToDevice(filename: string, bytes: Uint8Array, description: string) {
		// 180 is divisible by three, so every non-final chunk is unpadded and its
		// decoded-byte accounting is exact. The final chunk can be padded safely.
		const rawChunkSize = 180;
		let uploadId: number | undefined;
		try {
			uploadId = await this.fileIntegerCall(
				`ferret.file_begin(${JSON.stringify(filename)}, ${bytes.length})`,
				'file_begin'
			);
			let offset = 0;
			for (let start = 0; start < bytes.length; start += rawChunkSize) {
				const end = Math.min(start + rawChunkSize, bytes.length);
				const chunk = this.bytesToBase64(bytes.slice(start, end));
				const written = await this.fileIntegerCall(
					`ferret.file_write(${uploadId}, ${offset}, b"${chunk}")`,
					'file_write'
				);
				if (written !== end - start) {
					throw new Error(
						`file_write at decoded offset ${offset} returned ${written}; expected ${end - start}`
					);
				}
				offset += written;
			}
			await this.pasteAndRun(`import ferret\nferret.file_end(${uploadId})\n`);
			uploadId = undefined;
		} catch (err) {
			if (uploadId !== undefined) {
				try {
					await this.pasteAndRun(`import ferret\nferret.file_cancel(${uploadId})\n`);
				} catch {
					// Preserve the original device error; cancellation is best effort.
				}
			}
			throw new Error(
				`Failed to upload ${description}: ${err instanceof Error ? err.message : String(err)}`
			);
		}
	}

	public runProject = async (projectData: ProjectData) => {
		await this.saveProjectToDevice(projectData);
	};

	public log = (msg: string) => {
		this.output += msg;
		console.log(msg);
	};

	public readLoop = async () => {
		try {
			while (this.keepreading) {
				const { value, done } = await this.reader.read();
				if (done) {
					this.reader.releaseLock();
					break;
				}
				if (value) this.log(value);
			}
		} catch (err: any) {
			this.log(`\n--- Read error: ${err.message} ---\n`);
		}
		this.connected = false;
		this.attached = false;
		this.keepreading = false;
		this.reader = null;
		this.writer = null;
		this.port = null;
	};

	public disconnect = async () => {
		this.keepreading = false;
		try {
			if (this.reader) {
				await this.reader.cancel();
				this.reader = null;
			}
			if (this.writer) {
				await this.writer.close();
				this.writer = null;
			}
			if (this.readableStreamClosed) {
				await this.readableStreamClosed.catch(() => {});
			}
			if (this.writableStreamClosed) {
				await this.writableStreamClosed.catch(() => {});
			}
			if (this.port) {
				await this.port.close();
				this.port = null;
			}
		} catch (err: any) {
			this.log(`\n--- Disconnect error: ${err.message} ---\n`);
		}
		this.connected = false;
		this.attached = false;
		this.log('\n--- Disconnected ---\n');
	};
}

declare global {
	// eslint-disable-next-line no-var
	var __webSerialConnection: WebSerialConnection | undefined;
}

export function getWebSerialConnection() {
	globalThis.__webSerialConnection ??= new WebSerialConnection();
	return globalThis.__webSerialConnection;
}
