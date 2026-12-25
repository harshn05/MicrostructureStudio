using System.Runtime.InteropServices;
using System.Globalization;
using System.Text.Json;
using System.Text;
using Avalonia.Platform.Storage;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Avalonia.Threading;

namespace MicrostructureStudio;

public partial class MainWindow : Window
{
    private const int DefaultWidth = 800;
    private const int DefaultHeight = 600;
    private const int MaxDimension = 4096;
    private const double CompletionCoverage = 1.0; // 100.00%

    private SimulationSafeHandle? _simulation;
    private WriteableBitmap? _bitmap;
    private DispatcherTimer _timer;
    private int _simulationWidth = DefaultWidth;
    private int _simulationHeight = DefaultHeight;
    private bool _running;
    private long _lastTickTimestamp = Stopwatch.GetTimestamp();
    private uint _currentSeed = 123456789;
    private double _currentRate;
    private double _currentMinimumVelocity;
    private double _currentMaximumVelocity;
    private readonly List<double> _timeSteps = [];
    private RunConfiguration? _runConfiguration;

    public MainWindow()
    {
        InitializeComponent();
        ToggleControlPanelButton.Click += (_, _) => ToggleControlPanel();

        if (Design.IsDesignMode)
        {
            StatusText.Text = "DESIGN PREVIEW | Native engine disabled";
            return;
        }

        SeedBox.Text = _currentSeed.ToString(CultureInfo.InvariantCulture);
        if (!TryReadParameters(out double rate, out double minV, out double maxV))
            throw new InvalidOperationException("Default simulation parameters are invalid.");

        CreateWorker(_simulationWidth, _simulationHeight, _currentSeed, rate, minV, maxV);
        ApplyButton.Click += async (_, _) => await ApplyParametersAsync();
        ApplyDimensionsButton.Click += async (_, _) => await ApplyDimensionsAsync();
        StartButton.Click += async (_, _) => await ToggleRunningAsync();
        ResetButton.Click += async (_, _) => await ResetSimulationAsync();
        NewSeedButton.Click += async (_, _) => await CreateNewSeedAsync();
        ExportRunButton.Click += async (_, _) => await ExportRunRecordAsync();
        ImportRunButton.Click += async (_, _) => await ImportAndReplayRunRecordAsync();
        ExportGrainCsvButton.Click += async (_, _) => await ExportGrainCsvAsync();
        ExportAnalysisJsonButton.Click += async (_, _) => await ExportAnalysisJsonAsync();

        BeginRunRecord();
        _latestSnapshot = _worker!.CaptureSnapshotAsync().GetAwaiter().GetResult();
        ApplySnapshot(_latestSnapshot);
        StatusText.Text = "Ready";
    }

    private bool _controlPanelExpanded = true;
    private double _expandedControlPanelWidth = 380;

    private void ToggleControlPanel()
    {
        _controlPanelExpanded = !_controlPanelExpanded;

        if (_controlPanelExpanded)
        {
            MainContentGrid.ColumnDefinitions[0].Width =
                new GridLength(_expandedControlPanelWidth);
        }
        else
        {
            _expandedControlPanelWidth = Math.Clamp(
                ControlPanelBorder.Bounds.Width, 280, 620);
            MainContentGrid.ColumnDefinitions[0].Width = new GridLength(44);
        }

        ControlPanelContent.IsVisible = _controlPanelExpanded;
        ControlPanelSplitter.IsVisible = _controlPanelExpanded;
        ControlPanelBorder.Padding = _controlPanelExpanded
            ? new Thickness(10)
            : new Thickness(4);
        ToggleControlPanelButton.Content = _controlPanelExpanded
            ? "‹  Hide controls"
            : "›";
        ToggleControlPanelButton.HorizontalContentAlignment = _controlPanelExpanded
            ? Avalonia.Layout.HorizontalAlignment.Left
            : Avalonia.Layout.HorizontalAlignment.Center;
    }

    private void CreateWorker(int width, int height, uint seed,
        double rate, double minimumVelocity, double maximumVelocity)
    {
        var newBitmap = new WriteableBitmap(
            new PixelSize(width, height), new Vector(96, 96),
            PixelFormat.Rgba8888, AlphaFormat.Unpremul);

        SimulationWorker? oldWorker = _worker;
        _worker = null;
        oldWorker?.Dispose();
        _bitmap?.Dispose();

        _simulationWidth = width;
        _simulationHeight = height;
        _bitmap = newBitmap;
        Viewport.Source = _bitmap;
        UpdateDimensionLabel();

        var worker = new SimulationWorker(
            new NativeLiveSimulationSessionFactory(),
            width, height, seed, rate, minimumVelocity, maximumVelocity);
        _worker = worker;
        worker.SnapshotPublished += OnSnapshotPublished;
        _latestSnapshot = worker.CaptureSnapshotAsync().GetAwaiter().GetResult();
        ApplySnapshot(_latestSnapshot);
    }

    private void OnSnapshotPublished(SimulationWorkerSnapshot snapshot)
    {
        Interlocked.Exchange(ref _pendingSnapshot, snapshot);
        if (Interlocked.Exchange(ref _snapshotDispatchPending, 1) != 0)
            return;

        Dispatcher.UIThread.Post(() =>
        {
            SimulationWorkerSnapshot? latest = Interlocked.Exchange(ref _pendingSnapshot, null);
            if (latest is not null)
                ApplySnapshot(latest);
            Interlocked.Exchange(ref _snapshotDispatchPending, 0);

            if (Volatile.Read(ref _pendingSnapshot) is not null &&
                Interlocked.Exchange(ref _snapshotDispatchPending, 1) == 0)
            {
                Dispatcher.UIThread.Post(() =>
                {
                    SimulationWorkerSnapshot? pending = Interlocked.Exchange(ref _pendingSnapshot, null);
                    if (pending is not null) ApplySnapshot(pending);
                    Interlocked.Exchange(ref _snapshotDispatchPending, 0);
                });
            }
        });
    }

    private void ApplySnapshot(SimulationWorkerSnapshot snapshot)
    {
        _latestSnapshot = snapshot;
        _running = snapshot.State == SimulationWorkerState.Running;
        StartButton.Content = _running ? "Ⅱ Pause" : "▶ Start";

        if (_bitmap is not null && snapshot.RgbaFrame.Length == checked(_simulationWidth * _simulationHeight * 4))
        {
            using var framebuffer = _bitmap.Lock();
            int sourceStride = checked(_simulationWidth * 4);
            for (int y = 0; y < _simulationHeight; y++)
                Marshal.Copy(snapshot.RgbaFrame, y * sourceStride,
                    IntPtr.Add(framebuffer.Address, y * framebuffer.RowBytes), sourceStride);
            Viewport.InvalidateVisual();
        }

        if (snapshot.Error is not null)
        {
            StatusText.Text = $"SIMULATION ERROR | {snapshot.Error.Message}";
            return;
        }

        SimulationMetrics metrics = snapshot.Metrics;
        if (snapshot.State == SimulationWorkerState.Completed)
            StatusText.Text = $"COMPLETE | t = {metrics.SimulationTime:F2} s | Nuclei = {metrics.NucleusCount} | Coverage = {metrics.Coverage * 100:F2}% | Reset to run again";
        else if (snapshot.State == SimulationWorkerState.Running)
            StatusText.Text = $"RUNNING | t = {metrics.SimulationTime:F2} s | Nuclei = {metrics.NucleusCount} | Coverage = {metrics.Coverage * 100:F2}%";
        else if (snapshot.State == SimulationWorkerState.Paused)
            StatusText.Text = $"PAUSED | t = {metrics.SimulationTime:F2} s | Nuclei = {metrics.NucleusCount} | Coverage = {metrics.Coverage * 100:F2}%";
    }

    private void UpdateDimensionLabel()
    {
        DimensionLabel.Text = $"{_simulationWidth} × {_simulationHeight} px";
    }

    private async Task ApplyParametersAsync()
    {
        if (_worker is null) return;
        if (!TryReadSeed(out uint seed))
        {
            StatusText.Text = "Invalid seed. Enter an unsigned 32-bit integer.";
            return;
        }
        if (!TryReadParameters(out double rate, out double minV, out double maxV))
        {
            StatusText.Text = "Invalid parameters: rate >= 0 and 0 < Vmin <= Vmax.";
            return;
        }

        try
        {
            _running = false;
            await _worker.ResetAsync(seed);
            await _worker.SetParametersAsync(rate, minV, maxV);
            _currentSeed = seed;
            _currentRate = rate;
            _currentMinimumVelocity = minV;
            _currentMaximumVelocity = maxV;
            SeedBox.Text = seed.ToString(CultureInfo.InvariantCulture);
            BeginRunRecord();
            StatusText.Text = $"New run configured | Seed: {_currentSeed} | Rate: {rate:G4} | Velocity: {minV:G4}–{maxV:G4} px/s";
        }
        catch (Exception ex) { StatusText.Text = $"Parameter update failed: {ex.Message}"; }
    }

    private async Task ToggleRunningAsync()
    {
        if (_worker is null) return;
        try
        {
            if (_latestSnapshot?.State == SimulationWorkerState.Completed)
            {
                StatusText.Text = "Simulation complete. Reset to start a new run.";
                return;
            }

            if (_latestSnapshot?.State == SimulationWorkerState.Running)
                await _worker.PauseAsync();
            else
                await _worker.StartAsync();
        }
        catch (Exception ex) { StatusText.Text = $"Simulation command failed: {ex.Message}"; }
    }

    private async Task ResetSimulationAsync()
    {
        if (_worker is null) return;
        if (!TryReadSeed(out uint seed))
        {
            StatusText.Text = "Invalid seed. Enter an unsigned 32-bit integer.";
            return;
        }

        try
        {
            await _worker.ResetAsync(seed);
            await _worker.SetParametersAsync(_currentRate, _currentMinimumVelocity, _currentMaximumVelocity);
            _currentSeed = seed;
            SeedBox.Text = seed.ToString(CultureInfo.InvariantCulture);
            _running = false;
            BeginRunRecord();
            StatusText.Text = $"Reset | Seed: {_currentSeed} | Domain: {_simulationWidth} × {_simulationHeight} px";
        }
        catch (Exception ex) { StatusText.Text = $"Reset failed: {ex.Message}"; }
    }

    private bool TryReadSeed(out uint seed) =>
        uint.TryParse(SeedBox.Text, NumberStyles.None, CultureInfo.InvariantCulture, out seed);

    private bool TryReadParameters(out double rate, out double minV, out double maxV)
    {
        rate = minV = maxV = 0;
        return double.TryParse(RateBox.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out rate) &&
            double.TryParse(MinVelocityBox.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out minV) &&
            double.TryParse(MaxVelocityBox.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out maxV) &&
            double.IsFinite(rate) && double.IsFinite(minV) && double.IsFinite(maxV) &&
            rate >= 0 && minV > 0 && maxV >= minV;
    }

    private void BeginRunRecord()
    {
        _timeSteps.Clear();
        _runConfiguration = new RunConfiguration(
            SchemaVersion: 1,
            Seed: _currentSeed,
            Width: _simulationWidth,
            Height: _simulationHeight,
            NucleationRate: _currentRate,
            MinimumVelocity: _currentMinimumVelocity,
            MaximumVelocity: _currentMaximumVelocity,
            CreatedUtc: DateTimeOffset.UtcNow);
    }

    private async Task CreateNewSeedAsync()
    {
        _currentSeed = unchecked((uint)Random.Shared.NextInt64(0, (long)uint.MaxValue + 1));
        SeedBox.Text = _currentSeed.ToString(CultureInfo.InvariantCulture);
        await ResetSimulationAsync();
    }

    private bool TryCreateAnalysisSnapshot(out AnalysisExportSnapshot? snapshot, out string error)
    {
        snapshot = null;
        error = string.Empty;

        if (_simulation is null || _simulation.IsClosed || _simulation.IsInvalid ||
            _runConfiguration is null)
        {
            error = "No active simulation run is available for export.";
            return false;
        }

        if (!int.TryParse(AreaHistogramBinsBox.Text, NumberStyles.None,
                CultureInfo.InvariantCulture, out int areaBins) ||
            !int.TryParse(RadiusHistogramBinsBox.Text, NumberStyles.None,
                CultureInfo.InvariantCulture, out int radiusBins) ||
            areaBins < 1 || areaBins > 1000 || radiusBins < 1 || radiusBins > 1000)
        {
            error = "Histogram bin counts must be integers between 1 and 1000.";
            return false;
        }

        try
        {
            // Capture every native value and the ordered area array before any await.
            int nucleusCount = NativeMethods.GetNucleusCount(_simulation);
            ulong[] areas = GrainStatisticsService.ReadPixelAreas(_simulation);
            if (areas.Length != nucleusCount)
                throw new InvalidOperationException("Native grain count changed during export snapshot capture.");

            var metrics = new RunMetrics(
                NativeMethods.GetSimulationTime(_simulation),
                nucleusCount,
                NativeMethods.GetCoverage(_simulation));

            snapshot = ScientificDataExporter.CreateSnapshot(
                _runConfiguration,
                metrics,
                _simulationWidth,
                _simulationHeight,
                areas,
                _timeSteps.Count,
                GrainHistogramConfiguration.FixedCount(areaBins),
                GrainHistogramConfiguration.FixedCount(radiusBins));
            return true;
        }
        catch (Exception ex)
        {
            error = ex.Message;
            return false;
        }
    }

    private async Task ExportGrainCsvAsync()
    {
        if (!TryCreateAnalysisSnapshot(out AnalysisExportSnapshot? snapshot, out string error))
        {
            StatusText.Text = $"CSV export failed: {error}";
            return;
        }

        try
        {
            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Export per-grain scientific data",
                SuggestedFileName = $"MicrostructureStudio-seed-{snapshot!.Run.Configuration.Seed}-grains.csv",
                DefaultExtension = "csv",
                FileTypeChoices = [new FilePickerFileType("CSV") { Patterns = ["*.csv"] }]
            });
            if (file is null)
                return;

            await using Stream stream = await file.OpenWriteAsync();
            await using var writer = new StreamWriter(stream, new UTF8Encoding(false));
            await writer.WriteAsync(ScientificDataExporter.ToCsv(snapshot));
            StatusText.Text = $"Grain CSV exported | Grains: {snapshot.Statistics.Grains.Count}";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"CSV export failed: {ex.Message}";
        }
    }

    private async Task ExportAnalysisJsonAsync()
    {
        if (!TryCreateAnalysisSnapshot(out AnalysisExportSnapshot? snapshot, out string error))
        {
            StatusText.Text = $"Analysis export failed: {error}";
            return;
        }

        try
        {
            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Export scientific analysis",
                SuggestedFileName = $"MicrostructureStudio-seed-{snapshot!.Run.Configuration.Seed}-analysis.json",
                DefaultExtension = "json",
                FileTypeChoices = [new FilePickerFileType("JSON analysis") { Patterns = ["*.json"] }]
            });
            if (file is null)
                return;

            await using Stream stream = await file.OpenWriteAsync();
            await using var writer = new StreamWriter(stream, new UTF8Encoding(false));
            await writer.WriteAsync(ScientificDataExporter.ToJson(snapshot));
            StatusText.Text = $"Scientific analysis exported | Grains: {snapshot.Statistics.Grains.Count}";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Analysis export failed: {ex.Message}";
        }
    }

    private async Task ImportAndReplayRunRecordAsync()
    {
        try
        {
            var files = await StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions
            {
                Title = "Import and replay simulation run",
                AllowMultiple = false,
                FileTypeFilter =
                [
                    new FilePickerFileType("JSON run records") { Patterns = ["*.json"] }
                ]
            });

            if (files.Count == 0)
                return;

            await using Stream stream = await files[0].OpenReadAsync();
            using var memory = new MemoryStream();
            byte[] buffer = new byte[81920];
            int read;
            while ((read = await stream.ReadAsync(buffer.AsMemory())) > 0)
            {
                if (memory.Length + read > SimulationRunRecordValidator.MaximumInputBytes)
                {
                    StatusText.Text = $"Import failed: file exceeds the {SimulationRunRecordValidator.MaximumInputBytes} byte limit.";
                    return;
                }
                memory.Write(buffer, 0, read);
            }

            string json = new UTF8Encoding(false, true).GetString(memory.ToArray());
            if (!SimulationRunRecordValidator.TryParse(json, out ValidatedSimulationRunRecord? record, out string validationError))
            {
                StatusText.Text = $"Import validation failed: {validationError}";
                return;
            }

            StatusText.Text = "Replaying imported record in an isolated temporary simulation...";
            ReplayResult result = await Task.Run(() =>
                new SimulationReplayService(new NativeSimulationReplaySessionFactory()).Replay(record!));

            if (result.Status == ReplayStatus.Success)
            {
                StatusText.Text =
                    $"REPLAY VERIFIED | t = {result.ActualSimulationTime:F6} s | " +
                    $"Nuclei = {result.ActualNucleusCount} | Coverage = {result.ActualCoverage * 100:F4}% | Active run unchanged";
            }
            else
            {
                StatusText.Text = result.Status == ReplayStatus.Mismatch
                    ? $"REPLAY MISMATCH | {string.Join(" ", result.Diagnostics)} | Active run unchanged"
                    : $"REPLAY FAILED | {string.Join(" ", result.Diagnostics)} | Active run unchanged";
            }
        }
        catch (DecoderFallbackException)
        {
            StatusText.Text = "Import failed: the file is not valid UTF-8 JSON.";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Import failed: {ex.Message}";
        }
    }

    private async Task ExportRunRecordAsync()
    {
        if (_simulation is null || _simulation.IsClosed || _simulation.IsInvalid || _runConfiguration is null)
            return;

        try
        {
            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Export simulation run",
                SuggestedFileName = $"MicrostructureStudio-seed-{_currentSeed}.json",
                DefaultExtension = "json",
                FileTypeChoices =
                [
                    new FilePickerFileType("JSON") { Patterns = ["*.json"] }
                ]
            });

            if (file is null)
                return;

            var record = new SimulationRunRecord(
                Configuration: _runConfiguration,
                TimeSteps: _timeSteps.ToArray(),
                Metrics: new RunMetrics(
                    NativeMethods.GetSimulationTime(_simulation),
                    NativeMethods.GetNucleusCount(_simulation),
                    NativeMethods.GetCoverage(_simulation)),
                ReproducibilityNote:
                    "The event stream is reproducible for the same seed, configuration, compatible native build/runtime, " +
                    "and identical final accumulated simulation time, independent of timestep partitioning. " +
                    "The recorded timestep sequence is retained for provenance. Bitwise identity across different " +
                    "compilers or standard-library implementations is not guaranteed.");

            await using var stream = await file.OpenWriteAsync();
            await JsonSerializer.SerializeAsync(stream, record,
                new JsonSerializerOptions { WriteIndented = true });
            StatusText.Text = $"Run record exported | Seed: {_currentSeed} | Steps: {_timeSteps.Count}";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Export failed: {ex.Message}";
        }
    }

    private void OnTimerTick(object? sender, EventArgs e)
    {
        if (!_running || _simulation is null || _simulation.IsClosed || _simulation.IsInvalid)
            return;

        // Stop before another native step once the domain is effectively transformed.
        double coverageBefore = NativeMethods.GetCoverage(_simulation!);
        if (coverageBefore >= CompletionCoverage)
        {
            CompleteSimulation(coverageBefore);
            return;
        }

        long now = Stopwatch.GetTimestamp();
        double dt = Math.Clamp(
            Stopwatch.GetElapsedTime(_lastTickTimestamp, now).TotalSeconds,
            0.001,
            0.1);
        _lastTickTimestamp = now;

        NativeMethods.Step(_simulation!, dt);
        _timeSteps.Add(dt);
        RenderFrame();

        double time = NativeMethods.GetSimulationTime(_simulation!);
        int nuclei = NativeMethods.GetNucleusCount(_simulation!);
        double coverage = NativeMethods.GetCoverage(_simulation!);

        if (coverage >= CompletionCoverage)
        {
            CompleteSimulation(coverage);
            return;
        }

        StatusText.Text =
            $"RUNNING | t = {time:F2} s | Nuclei = {nuclei} | Coverage = {coverage * 100:F2}%";
    }

    private void CompleteSimulation(double coverage)
    {
        _running = false;
        StartButton.Content = "▶ Start";
        StatusText.Text =
            $"COMPLETE | t = {NativeMethods.GetSimulationTime(_simulation!):F2} s | " +
            $"Nuclei = {NativeMethods.GetNucleusCount(_simulation!)} | " +
            $"Coverage = {coverage * 100:F2}% | Reset to run again";
    }

    private void RenderFrame()
    {
        if (_bitmap is null || _simulation is null || _simulation.IsClosed || _simulation.IsInvalid)
            return;

        using var framebuffer = _bitmap.Lock();
        NativeMethods.RenderRgba(_simulation!, framebuffer.Address, framebuffer.RowBytes);
        Viewport.InvalidateVisual();
    }

    protected override void OnClosed(EventArgs e)
    {
        _timer.Stop();
        _simulation?.Dispose();
        _simulation = null;
        _bitmap?.Dispose();
        _bitmap = null;
        base.OnClosed(e);
    }
}    private async Task ApplyDimensionsAsync()
    {
        if (!TryReadSeed(out uint seed))
        {
            StatusText.Text = "Invalid seed. Enter an unsigned 32-bit integer.";
            return;
        }
        if (!TryReadParameters(out double rate, out double minV, out double maxV))
        {
            StatusText.Text = "Invalid parameters: rate >= 0 and 0 < Vmin <= Vmax.";
            return;
        }
        if (!int.TryParse(XPixelsBox.Text, NumberStyles.Integer, CultureInfo.InvariantCulture, out int width) ||
            !int.TryParse(YPixelsBox.Text, NumberStyles.Integer, CultureInfo.InvariantCulture, out int height) ||
            width < 64 || height < 64 || width > MaxDimension || height > MaxDimension)
        {
            StatusText.Text = $"Invalid dimensions. Enter X and Y between 64 and {MaxDimension}.";
            return;
        }

        try
        {
            CreateWorker(width, height, seed, rate, minV, maxV);
            _currentSeed = seed;
            _currentRate = rate;
            _currentMinimumVelocity = minV;
            _currentMaximumVelocity = maxV;
            SeedBox.Text = seed.ToString(CultureInfo.InvariantCulture);
            BeginRunRecord();
            await Task.CompletedTask;
            StatusText.Text = $"New run | Seed: {_currentSeed} | Domain: {width} × {height} px";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Could not create simulation: {ex.Message}";
        }
    }

    private void UpdateDimensionLabel()
    {
        DimensionLabel.Text = $"{_simulationWidth} × {_simulationHeight} px";
    }

    private void ApplyParameters()
    {
        if (_simulation is null || _simulation.IsClosed || _simulation.IsInvalid)
            return;

        if (!TryReadSeed(out uint seed))
        {
            StatusText.Text = "Invalid seed. Enter an unsigned 32-bit integer.";
            return;
        }

        if (!TryReadParameters(out double rate, out double minV, out double maxV))
        {
            StatusText.Text = "Invalid parameters: rate >= 0 and 0 < Vmin <= Vmax.";
            return;
        }

        _running = false;
        StartButton.Content = "▶ Start";
        _currentSeed = seed;
        SeedBox.Text = seed.ToString(CultureInfo.InvariantCulture);
        NativeMethods.Reset(_simulation!, _currentSeed);
        NativeMethods.SetParameters(_simulation!, rate, minV, maxV);
        _currentRate = rate;
        _currentMinimumVelocity = minV;
        _currentMaximumVelocity = maxV;
        BeginRunRecord();
        RenderFrame();
        StatusText.Text = $"New run configured | Seed: {_currentSeed} | Rate: {rate:G4} | Velocity: {minV:G4}–{maxV:G4} px/s";
    }

    private void ToggleRunning()
    {
        if (_simulation is null || _simulation.IsClosed || _simulation.IsInvalid)
            return;

        if (NativeMethods.GetCoverage(_simulation!) >= CompletionCoverage)
        {
            StatusText.Text = "Simulation complete. Reset to start a new run.";
            return;
        }

        _running = !_running;
        StartButton.Content = _running ? "Ⅱ Pause" : "▶ Start";
        _lastTickTimestamp = Stopwatch.GetTimestamp();
        StatusText.Text = _running ? "RUNNING | Initializing simulation..." : "PAUSED";
    }

    private void ResetSimulation()
    {
        if (_simulation is null || _simulation.IsClosed || _simulation.IsInvalid)
            return;

        if (!TryReadSeed(out uint seed))
        {
            StatusText.Text = "Invalid seed. Enter an unsigned 32-bit integer.";
            return;
        }

        _currentSeed = seed;
        SeedBox.Text = seed.ToString(CultureInfo.InvariantCulture);
        NativeMethods.Reset(_simulation!, _currentSeed);
        NativeMethods.SetParameters(_simulation!, _currentRate, _currentMinimumVelocity, _currentMaximumVelocity);
        _running = false;
        StartButton.Content = "▶ Start";
        BeginRunRecord();
        RenderFrame();
        StatusText.Text = $"Reset | Seed: {_currentSeed} | Domain: {_simulationWidth} × {_simulationHeight} px";
    }


    private bool TryReadSeed(out uint seed) =>
        uint.TryParse(SeedBox.Text, NumberStyles.None, CultureInfo.InvariantCulture, out seed);

    private bool TryReadParameters(out double rate, out double minV, out double maxV)
    {
        rate = minV = maxV = 0;
        return double.TryParse(RateBox.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out rate) &&
            double.TryParse(MinVelocityBox.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out minV) &&
            double.TryParse(MaxVelocityBox.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out maxV) &&
            double.IsFinite(rate) && double.IsFinite(minV) && double.IsFinite(maxV) &&
            rate >= 0 && minV > 0 && maxV >= minV;
    }

    private void BeginRunRecord()
    {
        _timeSteps.Clear();
        _runConfiguration = new RunConfiguration(
            SchemaVersion: 1,
            Seed: _currentSeed,
            Width: _simulationWidth,
            Height: _simulationHeight,
            NucleationRate: _currentRate,
            MinimumVelocity: _currentMinimumVelocity,
            MaximumVelocity: _currentMaximumVelocity,
            CreatedUtc: DateTimeOffset.UtcNow);
    }

    private void CreateNewSeed()
    {
        _currentSeed = unchecked((uint)Random.Shared.NextInt64(0, (long)uint.MaxValue + 1));
        SeedBox.Text = _currentSeed.ToString(CultureInfo.InvariantCulture);
        ResetSimulation();
    }

    private bool TryCreateAnalysisSnapshot(out AnalysisExportSnapshot? snapshot, out string error)
    {
        snapshot = null;
        error = string.Empty;

        if (_simulation is null || _simulation.IsClosed || _simulation.IsInvalid ||
            _runConfiguration is null)
        {
            error = "No active simulation run is available for export.";
            return false;
        }

        if (!int.TryParse(AreaHistogramBinsBox.Text, NumberStyles.None,
                CultureInfo.InvariantCulture, out int areaBins) ||
            !int.TryParse(RadiusHistogramBinsBox.Text, NumberStyles.None,
                CultureInfo.InvariantCulture, out int radiusBins) ||
            areaBins < 1 || areaBins > 1000 || radiusBins < 1 || radiusBins > 1000)
        {
            error = "Histogram bin counts must be integers between 1 and 1000.";
            return false;
        }

        try
        {
            // Capture every native value and the ordered area array before any await.
            int nucleusCount = NativeMethods.GetNucleusCount(_simulation);
            ulong[] areas = GrainStatisticsService.ReadPixelAreas(_simulation);
            if (areas.Length != nucleusCount)
                throw new InvalidOperationException("Native grain count changed during export snapshot capture.");

            var metrics = new RunMetrics(
                NativeMethods.GetSimulationTime(_simulation),
                nucleusCount,
                NativeMethods.GetCoverage(_simulation));

            snapshot = ScientificDataExporter.CreateSnapshot(
                _runConfiguration,
                metrics,
                _simulationWidth,
                _simulationHeight,
                areas,
                _timeSteps.Count,
                GrainHistogramConfiguration.FixedCount(areaBins),
                GrainHistogramConfiguration.FixedCount(radiusBins));
            return true;
        }
        catch (Exception ex)
        {
            error = ex.Message;
            return false;
        }
    }

    private async Task ExportGrainCsvAsync()
    {
        if (!TryCreateAnalysisSnapshot(out AnalysisExportSnapshot? snapshot, out string error))
        {
            StatusText.Text = $"CSV export failed: {error}";
            return;
        }

        try
        {
            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Export per-grain scientific data",
                SuggestedFileName = $"MicrostructureStudio-seed-{snapshot!.Run.Configuration.Seed}-grains.csv",
                DefaultExtension = "csv",
                FileTypeChoices = [new FilePickerFileType("CSV") { Patterns = ["*.csv"] }]
            });
            if (file is null)
                return;

            await using Stream stream = await file.OpenWriteAsync();
            await using var writer = new StreamWriter(stream, new UTF8Encoding(false));
            await writer.WriteAsync(ScientificDataExporter.ToCsv(snapshot));
            StatusText.Text = $"Grain CSV exported | Grains: {snapshot.Statistics.Grains.Count}";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"CSV export failed: {ex.Message}";
        }
    }

    private async Task ExportAnalysisJsonAsync()
    {
        if (!TryCreateAnalysisSnapshot(out AnalysisExportSnapshot? snapshot, out string error))
        {
            StatusText.Text = $"Analysis export failed: {error}";
            return;
        }

        try
        {
            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Export scientific analysis",
                SuggestedFileName = $"MicrostructureStudio-seed-{snapshot!.Run.Configuration.Seed}-analysis.json",
                DefaultExtension = "json",
                FileTypeChoices = [new FilePickerFileType("JSON analysis") { Patterns = ["*.json"] }]
            });
            if (file is null)
                return;

            await using Stream stream = await file.OpenWriteAsync();
            await using var writer = new StreamWriter(stream, new UTF8Encoding(false));
            await writer.WriteAsync(ScientificDataExporter.ToJson(snapshot));
            StatusText.Text = $"Scientific analysis exported | Grains: {snapshot.Statistics.Grains.Count}";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Analysis export failed: {ex.Message}";
        }
    }

    private async Task ImportAndReplayRunRecordAsync()
    {
        try
        {
            var files = await StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions
            {
                Title = "Import and replay simulation run",
                AllowMultiple = false,
                FileTypeFilter =
                [
                    new FilePickerFileType("JSON run records") { Patterns = ["*.json"] }
                ]
            });

            if (files.Count == 0)
                return;

            await using Stream stream = await files[0].OpenReadAsync();
            using var memory = new MemoryStream();
            byte[] buffer = new byte[81920];
            int read;
            while ((read = await stream.ReadAsync(buffer.AsMemory())) > 0)
            {
                if (memory.Length + read > SimulationRunRecordValidator.MaximumInputBytes)
                {
                    StatusText.Text = $"Import failed: file exceeds the {SimulationRunRecordValidator.MaximumInputBytes} byte limit.";
                    return;
                }
                memory.Write(buffer, 0, read);
            }

            string json = new UTF8Encoding(false, true).GetString(memory.ToArray());
            if (!SimulationRunRecordValidator.TryParse(json, out ValidatedSimulationRunRecord? record, out string validationError))
            {
                StatusText.Text = $"Import validation failed: {validationError}";
                return;
            }

            StatusText.Text = "Replaying imported record in an isolated temporary simulation...";
            ReplayResult result = await Task.Run(() =>
                new SimulationReplayService(new NativeSimulationReplaySessionFactory()).Replay(record!));

            if (result.Status == ReplayStatus.Success)
            {
                StatusText.Text =
                    $"REPLAY VERIFIED | t = {result.ActualSimulationTime:F6} s | " +
                    $"Nuclei = {result.ActualNucleusCount} | Coverage = {result.ActualCoverage * 100:F4}% | Active run unchanged";
            }
            else
            {
                StatusText.Text = result.Status == ReplayStatus.Mismatch
                    ? $"REPLAY MISMATCH | {string.Join(" ", result.Diagnostics)} | Active run unchanged"
                    : $"REPLAY FAILED | {string.Join(" ", result.Diagnostics)} | Active run unchanged";
            }
        }
        catch (DecoderFallbackException)
        {
            StatusText.Text = "Import failed: the file is not valid UTF-8 JSON.";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Import failed: {ex.Message}";
        }
    }

    private async Task ExportRunRecordAsync()
    {
        if (_simulation is null || _simulation.IsClosed || _simulation.IsInvalid || _runConfiguration is null)
            return;

        try
        {
            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Export simulation run",
                SuggestedFileName = $"MicrostructureStudio-seed-{_currentSeed}.json",
                DefaultExtension = "json",
                FileTypeChoices =
                [
                    new FilePickerFileType("JSON") { Patterns = ["*.json"] }
                ]
            });

            if (file is null)
                return;

            var record = new SimulationRunRecord(
                Configuration: _runConfiguration,
                TimeSteps: _timeSteps.ToArray(),
                Metrics: new RunMetrics(
                    NativeMethods.GetSimulationTime(_simulation),
                    NativeMethods.GetNucleusCount(_simulation),
                    NativeMethods.GetCoverage(_simulation)),
                ReproducibilityNote:
                    "The event stream is reproducible for the same seed, configuration, compatible native build/runtime, " +
                    "and identical final accumulated simulation time, independent of timestep partitioning. " +
                    "The recorded timestep sequence is retained for provenance. Bitwise identity across different " +
                    "compilers or standard-library implementations is not guaranteed.");

            await using var stream = await file.OpenWriteAsync();
            await JsonSerializer.SerializeAsync(stream, record,
                new JsonSerializerOptions { WriteIndented = true });
            StatusText.Text = $"Run record exported | Seed: {_currentSeed} | Steps: {_timeSteps.Count}";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Export failed: {ex.Message}";
        }
    }

    private void OnTimerTick(object? sender, EventArgs e)
    {
        if (!_running || _simulation is null || _simulation.IsClosed || _simulation.IsInvalid)
            return;

        // Stop before another native step once the domain is effectively transformed.
        double coverageBefore = NativeMethods.GetCoverage(_simulation!);
        if (coverageBefore >= CompletionCoverage)
        {
            CompleteSimulation(coverageBefore);
            return;
        }

        long now = Stopwatch.GetTimestamp();
        double dt = Math.Clamp(
            Stopwatch.GetElapsedTime(_lastTickTimestamp, now).TotalSeconds,
            0.001,
            0.1);
        _lastTickTimestamp = now;

        NativeMethods.Step(_simulation!, dt);
        _timeSteps.Add(dt);
        RenderFrame();

        double time = NativeMethods.GetSimulationTime(_simulation!);
        int nuclei = NativeMethods.GetNucleusCount(_simulation!);
        double coverage = NativeMethods.GetCoverage(_simulation!);

        if (coverage >= CompletionCoverage)
        {
            CompleteSimulation(coverage);
            return;
        }

        StatusText.Text =
            $"RUNNING | t = {time:F2} s | Nuclei = {nuclei} | Coverage = {coverage * 100:F2}%";
    }

    private void CompleteSimulation(double coverage)
    {
        _running = false;
        StartButton.Content = "▶ Start";
        StatusText.Text =
            $"COMPLETE | t = {NativeMethods.GetSimulationTime(_simulation!):F2} s | " +
            $"Nuclei = {NativeMethods.GetNucleusCount(_simulation!)} | " +
            $"Coverage = {coverage * 100:F2}% | Reset to run again";
    }

    private void RenderFrame()
    {
        if (_bitmap is null || _simulation is null || _simulation.IsClosed || _simulation.IsInvalid)
            return;

        using var framebuffer = _bitmap.Lock();
        NativeMethods.RenderRgba(_simulation!, framebuffer.Address, framebuffer.RowBytes);
        Viewport.InvalidateVisual();
    }

    protected override void OnClosed(EventArgs e)
    {
        _timer.Stop();
        _simulation?.Dispose();
        _simulation = null;
        _bitmap?.Dispose();
        _bitmap = null;
        base.OnClosed(e);
    }
}
