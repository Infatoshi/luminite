using System.Buffers.Binary;
using System.IO.Compression;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using Microsoft.Xna.Framework.Content;
using Microsoft.Xna.Framework.Graphics;

namespace XnbDump;

internal static class Program
{
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull
    };

    public static int Main(string[] args)
    {
        if (!Options.TryParse(args, out Options? options, out string error))
        {
            Console.Error.WriteLine(error);
            Console.Error.WriteLine("usage: XnbDump --input PATH [--output PATH] [--force]");
            return 2;
        }

        string inputRoot = Path.GetFullPath(options!.Input);
        string outputRoot = Path.GetFullPath(options.Output ?? DefaultOutput());
        if (!Directory.Exists(inputRoot))
        {
            Console.Error.WriteLine($"XnbDump: input directory does not exist: {inputRoot}");
            return 2;
        }

        Directory.CreateDirectory(outputRoot);
        string[] sources = Directory.EnumerateFiles(inputRoot, "*.xnb", SearchOption.AllDirectories)
            .OrderBy(path => RelativePath(inputRoot, path), StringComparer.Ordinal)
            .ToArray();

        int processed = 0;
        int skipped = 0;
        int raw = 0;
        int failed = 0;
        List<ManifestEntry> manifest = new(sources.Length);

        foreach (string source in sources)
        {
            string sourcePath = RelativePath(inputRoot, source);
            try
            {
                XnbContainer container = XnbContainer.Read(source);
                XnbContent content = XnbContent.Read(container.Payload);
                Extraction extraction = Extractor.Prepare(content, container.Payload, sourcePath);
                string outputPath = Path.Combine(outputRoot, extraction.RelativeOutput.Replace('/', Path.DirectorySeparatorChar));
                bool valid = !options.Force && extraction.IsValid(outputPath);
                string status;

                if (valid)
                {
                    status = "skipped";
                    skipped++;
                }
                else
                {
                    WriteAtomic(outputPath, extraction.Data);
                    status = extraction.IsRaw ? "raw" : "processed";
                    if (extraction.IsRaw)
                        raw++;
                    else
                        processed++;
                }

                manifest.Add(ManifestEntry.Success(
                    sourcePath,
                    content.ReaderType,
                    extraction.RelativeOutput,
                    status,
                    container.Compression,
                    extraction.Metadata));
            }
            catch (Exception exception)
            {
                failed++;
                manifest.Add(ManifestEntry.Failure(sourcePath, exception.Message));
                Console.Error.WriteLine($"XnbDump: {sourcePath}: {exception.Message}");
            }
        }

        WriteManifest(outputRoot, manifest);
        Console.WriteLine($"processed={processed} skipped={skipped} raw={raw} failed={failed}");
        return failed == 0 ? 0 : 1;
    }

    private static void WriteManifest(string outputRoot, List<ManifestEntry> entries)
    {
        string manifestPath = Path.Combine(outputRoot, "manifest.jsonl");
        string tempPath = manifestPath + $".tmp-{Environment.ProcessId}";
        try
        {
            using (FileStream stream = new(tempPath, FileMode.Create, FileAccess.Write, FileShare.None))
            using (StreamWriter writer = new(stream, new UTF8Encoding(false)))
            {
                foreach (ManifestEntry entry in entries)
                    writer.WriteLine(JsonSerializer.Serialize(entry, JsonOptions));
            }
            File.Move(tempPath, manifestPath, true);
        }
        finally
        {
            if (File.Exists(tempPath))
                File.Delete(tempPath);
        }
    }

    private static void WriteAtomic(string path, byte[] data)
    {
        string? directory = Path.GetDirectoryName(path);
        if (directory is not null)
            Directory.CreateDirectory(directory);
        string tempPath = path + $".tmp-{Environment.ProcessId}";
        try
        {
            File.WriteAllBytes(tempPath, data);
            File.Move(tempPath, path, true);
        }
        finally
        {
            if (File.Exists(tempPath))
                File.Delete(tempPath);
        }
    }

    private static string RelativePath(string root, string path) =>
        Path.GetRelativePath(root, path).Replace(Path.DirectorySeparatorChar, '/');

    private static string DefaultOutput()
    {
        DirectoryInfo? directory = new(Directory.GetCurrentDirectory());
        while (directory is not null)
        {
            if (File.Exists(Path.Combine(directory.FullName, "cs", "tools", "XnbDump", "XnbDump.csproj")))
                return Path.Combine(directory.FullName, "out", "cs", "assets");
            directory = directory.Parent;
        }
        return Path.Combine(Directory.GetCurrentDirectory(), "out", "cs", "assets");
    }
}

internal sealed record Options(string Input, string? Output, bool Force)
{
    public static bool TryParse(string[] args, out Options? options, out string error)
    {
        string? input = null;
        string? output = null;
        bool force = false;

        for (int index = 0; index < args.Length; index++)
        {
            switch (args[index])
            {
                case "--input" when index + 1 < args.Length:
                    input = args[++index];
                    break;
                case "--output" when index + 1 < args.Length:
                    output = args[++index];
                    break;
                case "--force":
                    force = true;
                    break;
                default:
                    options = null;
                    error = $"XnbDump: unknown or incomplete argument: {args[index]}";
                    return false;
            }
        }

        if (string.IsNullOrWhiteSpace(input))
        {
            options = null;
            error = "XnbDump: --input is required";
            return false;
        }

        options = new Options(input, output, force);
        error = string.Empty;
        return true;
    }
}

internal sealed class XnbContainer
{
    public required byte[] Payload { get; init; }
    public required string Compression { get; init; }

    public static XnbContainer Read(string path)
    {
        byte[] file = File.ReadAllBytes(path);
        if (file.Length < 10 || file[0] != (byte)'X' || file[1] != (byte)'N' || file[2] != (byte)'B')
            throw new InvalidDataException("invalid XNB signature");

        char platform = (char)file[3];
        if (platform != 'w')
            throw new NotSupportedException($"unsupported XNB platform: {platform}");
        byte version = file[4];
        if (version is not 4 and not 5)
            throw new NotSupportedException($"unsupported XNB version: {version}");

        byte flags = file[5];
        bool lzx = (flags & 0x80) != 0;
        bool lz4 = (flags & 0x40) != 0;
        if (lzx && lz4)
            throw new InvalidDataException("XNB has both LZX and LZ4 flags");

        int declaredLength = BinaryPrimitives.ReadInt32LittleEndian(file.AsSpan(6, 4));
        if (declaredLength != file.Length)
            throw new InvalidDataException($"XNB length is {file.Length}, header declares {declaredLength}");

        if (!lzx && !lz4)
        {
            return new XnbContainer
            {
                Payload = file[10..],
                Compression = "uncompressed"
            };
        }

        if (file.Length < 14)
            throw new InvalidDataException("compressed XNB header is truncated");
        int outputLength = BinaryPrimitives.ReadInt32LittleEndian(file.AsSpan(10, 4));
        if (outputLength < 0)
            throw new InvalidDataException("negative decompressed XNB size");
        ReadOnlySpan<byte> compressed = file.AsSpan(14);
        byte[] payload = lzx
            ? DecompressLzx(compressed, outputLength)
            : DecompressLz4(compressed, outputLength);

        return new XnbContainer
        {
            Payload = payload,
            Compression = lzx ? "lzx" : "lz4"
        };
    }

    private static byte[] DecompressLzx(ReadOnlySpan<byte> source, int outputLength)
    {
        using MemoryStream input = new(source.ToArray(), false);
        using MemoryStream output = new(new byte[outputLength], 0, outputLength, true, true);
        LzxDecoder decoder = new(16);
        int sourcePosition = 0;

        while (sourcePosition < source.Length)
        {
            if (source.Length - sourcePosition < 2)
                throw new InvalidDataException("truncated LZX block header");
            int high = input.ReadByte();
            int low = input.ReadByte();
            int blockSize = (high << 8) | low;
            int frameSize = 0x8000;
            sourcePosition += 2;

            if (high == 0xff)
            {
                if (source.Length - sourcePosition < 3)
                    throw new InvalidDataException("truncated extended LZX block header");
                frameSize = (low << 8) | input.ReadByte();
                blockSize = (input.ReadByte() << 8) | input.ReadByte();
                sourcePosition += 3;
            }

            if (blockSize == 0 || frameSize == 0)
                break;
            if (blockSize > source.Length - sourcePosition)
                throw new InvalidDataException("LZX block exceeds the container");
            if (frameSize > outputLength - output.Position)
                throw new InvalidDataException("LZX frame exceeds the declared output size");
            if (decoder.Decompress(input, blockSize, output, frameSize) != 0)
                throw new InvalidDataException("LZX decoder rejected a block");

            sourcePosition += blockSize;
            input.Position = sourcePosition;
        }

        if (output.Position != outputLength)
            throw new InvalidDataException($"LZX produced {output.Position} bytes, expected {outputLength}");
        return output.GetBuffer();
    }

    private static byte[] DecompressLz4(ReadOnlySpan<byte> source, int outputLength)
    {
        byte[] output = new byte[outputLength];
        int sourcePosition = 0;
        int outputPosition = 0;

        while (sourcePosition < source.Length)
        {
            byte token = source[sourcePosition++];
            int literalLength = ReadLz4Length(source, ref sourcePosition, token >> 4);
            if (literalLength > source.Length - sourcePosition || literalLength > output.Length - outputPosition)
                throw new InvalidDataException("LZ4 literal exceeds a buffer");
            source.Slice(sourcePosition, literalLength).CopyTo(output.AsSpan(outputPosition));
            sourcePosition += literalLength;
            outputPosition += literalLength;

            if (sourcePosition == source.Length)
                break;
            if (source.Length - sourcePosition < 2)
                throw new InvalidDataException("truncated LZ4 match offset");
            int offset = source[sourcePosition] | (source[sourcePosition + 1] << 8);
            sourcePosition += 2;
            if (offset == 0 || offset > outputPosition)
                throw new InvalidDataException("invalid LZ4 match offset");

            int matchLength = ReadLz4Length(source, ref sourcePosition, token & 0x0f) + 4;
            if (matchLength > output.Length - outputPosition)
                throw new InvalidDataException("LZ4 match exceeds the output buffer");
            int matchPosition = outputPosition - offset;
            for (int index = 0; index < matchLength; index++)
                output[outputPosition++] = output[matchPosition + index];
        }

        if (outputPosition != outputLength)
            throw new InvalidDataException($"LZ4 produced {outputPosition} bytes, expected {outputLength}");
        return output;
    }

    private static int ReadLz4Length(ReadOnlySpan<byte> source, ref int position, int length)
    {
        if (length != 15)
            return length;
        byte value;
        do
        {
            if (position >= source.Length)
                throw new InvalidDataException("truncated LZ4 length");
            value = source[position++];
            checked { length += value; }
        } while (value == 255);
        return length;
    }
}

internal sealed class XnbContent
{
    public required string ReaderType { get; init; }
    public required BinaryReader Reader { get; init; }

    public static XnbContent Read(byte[] payload)
    {
        BinaryReader reader = new(new MemoryStream(payload, false), Encoding.UTF8, false);
        int readerCount = Read7BitEncodedInt(reader);
        if (readerCount <= 0 || readerCount > 4096)
            throw new InvalidDataException($"invalid XNB reader count: {readerCount}");

        string[] readers = new string[readerCount];
        for (int index = 0; index < readerCount; index++)
        {
            readers[index] = reader.ReadString();
            _ = reader.ReadInt32();
        }

        _ = Read7BitEncodedInt(reader);
        int rootReader = Read7BitEncodedInt(reader);
        if (rootReader < 1 || rootReader > readers.Length)
            throw new InvalidDataException($"invalid root reader index: {rootReader}");

        return new XnbContent
        {
            ReaderType = readers[rootReader - 1],
            Reader = reader
        };
    }

    private static int Read7BitEncodedInt(BinaryReader reader)
    {
        uint value = 0;
        for (int shift = 0; shift < 35; shift += 7)
        {
            byte current = reader.ReadByte();
            value |= (uint)(current & 0x7f) << shift;
            if ((current & 0x80) == 0)
                return checked((int)value);
        }
        throw new InvalidDataException("invalid 7-bit integer");
    }
}

internal static class Extractor
{
    public static Extraction Prepare(XnbContent content, byte[] payload, string sourcePath)
    {
        if (content.ReaderType.Contains("Texture2DReader", StringComparison.Ordinal))
        {
            try
            {
                return ReadTexture(content.Reader, sourcePath);
            }
            catch (NotSupportedException)
            {
                return Raw(payload, sourcePath);
            }
        }
        if (content.ReaderType.Contains("SoundEffectReader", StringComparison.Ordinal))
            return ReadSound(content.Reader, sourcePath);

        return Raw(payload, sourcePath);
    }

    private static Extraction Raw(byte[] payload, string sourcePath)
    {
        string output = ChangeExtension(sourcePath, ".bin");
        return new Extraction(output, payload, true, new AssetMetadata { Kind = "raw" });
    }

    private static Extraction ReadTexture(BinaryReader reader, string sourcePath)
    {
        int formatValue = reader.ReadInt32();
        int width = reader.ReadInt32();
        int height = reader.ReadInt32();
        int mipLevels = reader.ReadInt32();
        if (width <= 0 || height <= 0 || mipLevels <= 0)
            throw new InvalidDataException("invalid texture dimensions or mip count");

        int dataLength = reader.ReadInt32();
        if (dataLength < 0)
            throw new InvalidDataException("negative texture data size");
        byte[] data = reader.ReadBytes(dataLength);
        if (data.Length != dataLength)
            throw new EndOfStreamException("truncated texture data");

        string format;
        byte[] rgba;
        switch (formatValue)
        {
            case 0:
                format = "Color";
                rgba = RequireRgba(data, width, height);
                break;
            case 4:
                format = "Dxt1";
                rgba = DxtUtil.DecompressDxt1(data, width, height);
                break;
            case 5:
                format = "Dxt3";
                rgba = DxtUtil.DecompressDxt3(data, width, height);
                break;
            case 6:
                format = "Dxt5";
                rgba = DxtUtil.DecompressDxt5(data, width, height);
                break;
            case 20:
                format = "ColorBgraEXT";
                rgba = RequireRgba(data, width, height);
                SwapRedBlue(rgba);
                break;
            case 21:
                format = "ColorSrgbEXT";
                rgba = RequireRgba(data, width, height);
                break;
            case 22:
                format = "Dxt5SrgbEXT";
                rgba = DxtUtil.DecompressDxt5(data, width, height);
                break;
            default:
                throw new NotSupportedException($"unsupported Texture2D surface format: {formatValue}");
        }

        byte[] png = PngWriter.Encode(width, height, rgba);
        AssetMetadata metadata = new()
        {
            Kind = "texture",
            TextureFormat = format,
            Width = width,
            Height = height,
            MipLevels = mipLevels
        };
        return new Extraction(ChangeExtension(sourcePath, ".png"), png, false, metadata);
    }

    private static Extraction ReadSound(BinaryReader reader, string sourcePath)
    {
        uint formatLength = reader.ReadUInt32();
        if (formatLength < 16 || formatLength > 65536)
            throw new InvalidDataException($"invalid sound format size: {formatLength}");
        byte[] format = reader.ReadBytes(checked((int)formatLength));
        if (format.Length != formatLength)
            throw new EndOfStreamException("truncated sound format");

        ushort formatTag = BinaryPrimitives.ReadUInt16LittleEndian(format.AsSpan(0, 2));
        ushort channels = BinaryPrimitives.ReadUInt16LittleEndian(format.AsSpan(2, 2));
        uint sampleRate = BinaryPrimitives.ReadUInt32LittleEndian(format.AsSpan(4, 4));
        uint averageBytes = BinaryPrimitives.ReadUInt32LittleEndian(format.AsSpan(8, 4));
        ushort blockAlign = BinaryPrimitives.ReadUInt16LittleEndian(format.AsSpan(12, 2));
        ushort bitsPerSample = BinaryPrimitives.ReadUInt16LittleEndian(format.AsSpan(14, 2));

        int dataLength = reader.ReadInt32();
        if (dataLength < 0)
            throw new InvalidDataException("negative sound data size");
        byte[] data = reader.ReadBytes(dataLength);
        if (data.Length != dataLength)
            throw new EndOfStreamException("truncated sound data");
        int loopStart = reader.ReadInt32();
        int loopLength = reader.ReadInt32();
        uint duration = reader.ReadUInt32();

        bool ogg = data.AsSpan().StartsWith("OggS"u8);
        string codec = ogg ? "Ogg" : CodecName(formatTag);
        string extension = ogg ? ".ogg" : SoundExtension(formatTag);
        byte[] output = ogg ? data : WaveWriter.Encode(format, data);
        AssetMetadata metadata = new()
        {
            Kind = "sound",
            SoundCodec = codec,
            FormatTag = $"0x{formatTag:x4}",
            Channels = channels,
            SampleRate = sampleRate,
            AverageBytesPerSecond = averageBytes,
            BlockAlign = blockAlign,
            BitsPerSample = bitsPerSample,
            DataBytes = dataLength,
            LoopStart = loopStart,
            LoopLength = loopLength,
            DurationMilliseconds = duration
        };
        return new Extraction(ChangeExtension(sourcePath, extension), output, false, metadata);
    }

    private static byte[] RequireRgba(byte[] data, int width, int height)
    {
        int expected = checked(width * height * 4);
        if (data.Length != expected)
            throw new InvalidDataException($"Color texture has {data.Length} bytes, expected {expected}");
        return data;
    }

    private static void SwapRedBlue(byte[] rgba)
    {
        for (int index = 0; index < rgba.Length; index += 4)
            (rgba[index], rgba[index + 2]) = (rgba[index + 2], rgba[index]);
    }

    private static string CodecName(ushort tag) => tag switch
    {
        0x0001 => "PCM",
        0x0002 => "MS ADPCM",
        0x0011 => "IMA ADPCM",
        0x0161 => "Windows Media Audio",
        0x0162 => "Windows Media Audio Professional",
        0x0166 => "XMA2",
        0xfffe => "WAVE_FORMAT_EXTENSIBLE",
        _ => $"WAVE_FORMAT_{tag:x4}"
    };

    private static string SoundExtension(ushort tag) => tag switch
    {
        0x0001 => ".wav",
        0x0002 => ".msadpcm.wav",
        0x0011 => ".imaadpcm.wav",
        0x0161 => ".wma.wav",
        0x0162 => ".wmapro.wav",
        0x0166 => ".xma2.wav",
        _ => $".codec-{tag:x4}.wav"
    };

    private static string ChangeExtension(string sourcePath, string extension) =>
        sourcePath[..^Path.GetExtension(sourcePath).Length] + extension;
}

internal sealed record Extraction(
    string RelativeOutput,
    byte[] Data,
    bool IsRaw,
    AssetMetadata Metadata)
{
    public bool IsValid(string path)
    {
        if (!File.Exists(path))
            return false;
        FileInfo info = new(path);
        if (info.Length != Data.Length)
            return false;
        using FileStream stream = File.OpenRead(path);
        byte[] buffer = new byte[65536];
        int position = 0;
        while (position < Data.Length)
        {
            int count = stream.Read(buffer, 0, Math.Min(buffer.Length, Data.Length - position));
            if (count == 0 || !buffer.AsSpan(0, count).SequenceEqual(Data.AsSpan(position, count)))
                return false;
            position += count;
        }
        return true;
    }
}

internal sealed class AssetMetadata
{
    public string? Kind { get; init; }
    public string? TextureFormat { get; init; }
    public int? Width { get; init; }
    public int? Height { get; init; }
    public int? MipLevels { get; init; }
    public string? SoundCodec { get; init; }
    public string? FormatTag { get; init; }
    public ushort? Channels { get; init; }
    public uint? SampleRate { get; init; }
    public uint? AverageBytesPerSecond { get; init; }
    public ushort? BlockAlign { get; init; }
    public ushort? BitsPerSample { get; init; }
    public int? DataBytes { get; init; }
    public int? LoopStart { get; init; }
    public int? LoopLength { get; init; }
    public uint? DurationMilliseconds { get; init; }
}

internal sealed class ManifestEntry
{
    [JsonPropertyName("source_path")]
    public required string SourcePath { get; init; }
    [JsonPropertyName("reader_type")]
    public required string ReaderType { get; init; }
    [JsonPropertyName("output_path")]
    public required string OutputPath { get; init; }
    [JsonPropertyName("status")]
    public required string Status { get; init; }
    [JsonPropertyName("container")]
    public string? Container { get; init; }
    [JsonPropertyName("kind")]
    public string? Kind { get; init; }
    [JsonPropertyName("texture_format")]
    public string? TextureFormat { get; init; }
    [JsonPropertyName("width")]
    public int? Width { get; init; }
    [JsonPropertyName("height")]
    public int? Height { get; init; }
    [JsonPropertyName("mip_levels")]
    public int? MipLevels { get; init; }
    [JsonPropertyName("sound_codec")]
    public string? SoundCodec { get; init; }
    [JsonPropertyName("format_tag")]
    public string? FormatTag { get; init; }
    [JsonPropertyName("channels")]
    public ushort? Channels { get; init; }
    [JsonPropertyName("sample_rate")]
    public uint? SampleRate { get; init; }
    [JsonPropertyName("average_bytes_per_second")]
    public uint? AverageBytesPerSecond { get; init; }
    [JsonPropertyName("block_align")]
    public ushort? BlockAlign { get; init; }
    [JsonPropertyName("bits_per_sample")]
    public ushort? BitsPerSample { get; init; }
    [JsonPropertyName("data_bytes")]
    public int? DataBytes { get; init; }
    [JsonPropertyName("loop_start")]
    public int? LoopStart { get; init; }
    [JsonPropertyName("loop_length")]
    public int? LoopLength { get; init; }
    [JsonPropertyName("duration_ms")]
    public uint? DurationMilliseconds { get; init; }
    [JsonPropertyName("error")]
    public string? Error { get; init; }

    public static ManifestEntry Success(
        string sourcePath,
        string readerType,
        string outputPath,
        string status,
        string container,
        AssetMetadata metadata) => new()
    {
        SourcePath = sourcePath,
        ReaderType = readerType,
        OutputPath = outputPath,
        Status = status,
        Container = container,
        Kind = metadata.Kind,
        TextureFormat = metadata.TextureFormat,
        Width = metadata.Width,
        Height = metadata.Height,
        MipLevels = metadata.MipLevels,
        SoundCodec = metadata.SoundCodec,
        FormatTag = metadata.FormatTag,
        Channels = metadata.Channels,
        SampleRate = metadata.SampleRate,
        AverageBytesPerSecond = metadata.AverageBytesPerSecond,
        BlockAlign = metadata.BlockAlign,
        BitsPerSample = metadata.BitsPerSample,
        DataBytes = metadata.DataBytes,
        LoopStart = metadata.LoopStart,
        LoopLength = metadata.LoopLength,
        DurationMilliseconds = metadata.DurationMilliseconds
    };

    public static ManifestEntry Failure(string sourcePath, string error) => new()
    {
        SourcePath = sourcePath,
        ReaderType = string.Empty,
        OutputPath = string.Empty,
        Status = "failed",
        Error = error
    };
}

internal static class WaveWriter
{
    public static byte[] Encode(byte[] format, byte[] data)
    {
        int formatPad = format.Length & 1;
        int dataPad = data.Length & 1;
        int riffSize = checked(4 + 8 + format.Length + formatPad + 8 + data.Length + dataPad);
        using MemoryStream stream = new(checked(riffSize + 8));
        using BinaryWriter writer = new(stream, Encoding.ASCII, true);
        writer.Write("RIFF"u8);
        writer.Write(riffSize);
        writer.Write("WAVE"u8);
        writer.Write("fmt "u8);
        writer.Write(format.Length);
        writer.Write(format);
        if (formatPad != 0)
            writer.Write((byte)0);
        writer.Write("data"u8);
        writer.Write(data.Length);
        writer.Write(data);
        if (dataPad != 0)
            writer.Write((byte)0);
        return stream.ToArray();
    }
}

internal static class PngWriter
{
    private static readonly byte[] Signature = [137, 80, 78, 71, 13, 10, 26, 10];

    public static byte[] Encode(int width, int height, byte[] rgba)
    {
        int stride = checked(width * 4);
        byte[] scanlines = new byte[checked((stride + 1) * height)];
        for (int row = 0; row < height; row++)
            rgba.AsSpan(row * stride, stride).CopyTo(scanlines.AsSpan(row * (stride + 1) + 1, stride));

        byte[] compressed;
        using (MemoryStream compressedStream = new())
        {
            using (ZLibStream zlib = new(compressedStream, CompressionLevel.SmallestSize, true))
                zlib.Write(scanlines);
            compressed = compressedStream.ToArray();
        }

        using MemoryStream png = new();
        png.Write(Signature);
        Span<byte> header = stackalloc byte[13];
        BinaryPrimitives.WriteInt32BigEndian(header[..4], width);
        BinaryPrimitives.WriteInt32BigEndian(header.Slice(4, 4), height);
        header[8] = 8;
        header[9] = 6;
        WriteChunk(png, "IHDR"u8, header);
        WriteChunk(png, "IDAT"u8, compressed);
        WriteChunk(png, "IEND"u8, ReadOnlySpan<byte>.Empty);
        return png.ToArray();
    }

    private static void WriteChunk(Stream stream, ReadOnlySpan<byte> type, ReadOnlySpan<byte> data)
    {
        Span<byte> integer = stackalloc byte[4];
        BinaryPrimitives.WriteInt32BigEndian(integer, data.Length);
        stream.Write(integer);
        stream.Write(type);
        stream.Write(data);

        uint crc = 0xffffffff;
        UpdateCrc(ref crc, type);
        UpdateCrc(ref crc, data);
        BinaryPrimitives.WriteUInt32BigEndian(integer, ~crc);
        stream.Write(integer);
    }

    private static void UpdateCrc(ref uint crc, ReadOnlySpan<byte> data)
    {
        foreach (byte value in data)
        {
            crc ^= value;
            for (int bit = 0; bit < 8; bit++)
                crc = (crc >> 1) ^ (0xedb88320u & (uint)-(int)(crc & 1));
        }
    }
}
