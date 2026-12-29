using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Avalonia.Platform.Storage;
using Avalonia.Threading;

namespace MicrostructureStudio;

public partial class MainWindow : Window
{
    private const int DefaultWidth = 800;
    private const int DefaultHeight = 600;
    private const int MaxDimension = 4096;
    private const double CompletionCoverage = 1.0;
    private const double MinimumViewportZoom = 1.0;
    private const double MaximumViewportZoom = 8.0;
    private const double ViewportZoomStep = 1.25;
    private double _viewportZoom = 1.0;
    private bool _isHandToolActive;
    private bool _isPanning;
    private Avalonia.Input.IPointer? _panPointer;
    private Point _panStartPointer;
    private Vector _panStartOffset;
    private Vector _viewportPanOffset;

    private SimulationWorker? _worker;
    private WriteableBitmap? _bitmap;
    private int _simulationWidth = DefaultWidth;
    private int _simulationHeight = DefaultHeight;
    private uint _currentSeed = 123456789;
    private double _currentRate;
    private double _currentMinimumVelocity;
    private double _currentMaximumVelocity;

    // Capacity-one latest-frame hand-off plus one scheduled dispatcher callback.
    private readonly LatestSimulationSnapshotMailbox _snapshotMailbox = new();
    private long _sessionGeneration;
    private int _snapshotDispatchPending;
    private bool _isClosing;
    private bool _shutdownStarted;
    private bool _shutdownComplete;
    private Action<SimulationWorkerSnapshot>? _snapshotHandler;
    private SimulationWorkerSnapshot? _latestWorkerSnapshot;
    private ManagedBaselineStart? _managedBaselineStart;
    private readonly DispatcherTimer _managedBaselineTimer = new(DispatcherPriority.Background)
    {
        Interval = TimeSpan.FromSeconds(5)
    };
    private static readonly TimeSpan UiHeartbeatInterval = TimeSpan.FromMilliseconds(100);
    private readonly UiResponsivenessMonitor _uiResponsiveness = new(UiHeartbeatInterval);
    private readonly DispatcherTimer _uiHeartbeatTimer = new(DispatcherPriority.Background)
    {
        Interval = UiHeartbeatInterval
    };

    internal UiResponsivenessDiagnostics UiDiagnostics => _uiResponsiveness.Diagnostics;

    private sealed record ManagedBaselineStart(
        DateTimeOffset StartedUtc,
        long StartedTimestamp,
        long Generation,
        RunConfiguration Configuration,
        int Width,
        int Height,
        uint Seed,
        double Rate,
        double MinimumVelocity,
        double MaximumVelocity,
        string SourceRevision,
        SimulationWorkerDiagnostics Worker,
        SnapshotMailboxDiagnostics Mailbox,
        UiResponsivenessDiagnostics Ui);

    public MainWindow()
    {
        InitializeComponent();
        _uiHeartbeatTimer.Tick += (_, _) => _uiResponsiveness.RecordHeartbeat(System.Diagnostics.Stopwatch.GetTimestamp());
        _managedBaselineTimer.Tick += async (_, _) => await FinishManagedBaselineCaptureAsync();
        Closing += (_, e) =>
        {
            if (_shutdownComplete)
                return;

            e.Cancel = true;
            _uiHeartbeatTimer.Stop();
            if (!_shutdownStarted)
            {
                _shutdownStarted = true;
                _ = CloseAfterWorkerStopsAsync();
            }
        };
        ToggleControlPanelButton.Click += (_, _) => ToggleControlPanel();
        ZoomInButton.Click += (_, _) => ChangeViewportZoom(ViewportZoomStep);
        ZoomOutButton.Click += (_, _) => ChangeViewportZoom(1.0 / ViewportZoomStep);
        ResetViewButton.Click += (_, _) => ResetViewportZoom();
        HandToolButton.Click += (_, _) => ToggleHandTool();
        Viewport.PointerPressed += OnViewportPointerPressed;
        Viewport.PointerWheelChanged += OnViewportPointerWheelChanged;
        Viewport.PointerMoved += OnViewportPointerMoved;
        Viewport.PointerReleased += OnViewportPointerReleased;
        Viewport.PointerCaptureLost += OnViewportPointerCaptureLost;
        UpdateViewportZoom();

        if (Design.IsDesignMode)
        {
            StatusText.Text = "DESIGN PREVIEW | Native engine disabled";
            return;
        }

        SeedBox.Text = _currentSeed.ToString(CultureInfo.InvariantCulture);
        _currentRate = 0.000012;
        _currentMinimumVelocity = 35;
        _currentMaximumVelocity = 65;

        ApplyButton.Click += async (_, _) => await ApplyParametersAsync();
        CaptureBaselineButton.Click += (_, _) => StartManagedBaselineCapture();
        ApplyDimensionsButton.Click += async (_, _) => await ApplyDimensionsAsync();
        StartButton.Click += async (_, _) => await ToggleRunningAsync();
        ResetButton.Click += async (_, _) => await ResetSimulationAsync();
        NewSeedButton.Click += async (_, _) => await CreateNewSeedAsync();
        ExportRunButton.Click += async (_, _) => await ExportRunRecordAsync();
        ImportRunButton.Click += async (_, _) => await ImportAndReplayRunRecordAsync();
        ExportGrainCsvButton.Click += async (_, _) => await ExportGrainCsvAsync();
        ExportAnalysisJsonButton.Click += async (_, _) => await ExportAnalysisJsonAsync();

        if (!CreateSimulation(_simulationWidth, _simulationHeight, _currentSeed))
            throw new InvalidOperationException("Could not create the native simulation.");

        StatusText.Text = $"Ready | Seed: {_currentSeed} | Domain: {_simulationWidth} × {_simulationHeight} px";
        _uiResponsiveness.StartHeartbeatSchedule(System.Diagnostics.Stopwatch.GetTimestamp());
        _uiHeartbeatTimer.Start();
    }

    private void ChangeViewportZoom(double factor)
    {
        _viewportZoom = Math.Clamp(
            _viewportZoom * factor,
            MinimumViewportZoom,
            MaximumViewportZoom);
        if (_viewportZoom == MinimumViewportZoom)
            _viewportPanOffset = default;
        ClampViewportPanOffset();
        UpdateViewportZoom();
    }

    private void ToggleHandTool()
    {
        _isHandToolActive = !_isHandToolActive;
        if (!_isHandToolActive && _isPanning)
            _panPointer?.Capture(null);

        HandToolButton.Background = _isHandToolActive
            ? new SolidColorBrush(Color.Parse("#3978D5"))
            : new SolidColorBrush(Color.Parse("#273449"));
        ToolTip.SetTip(HandToolButton, _isHandToolActive
            ? "Pan tool active: drag the image to move it"
            : "Pan tool: drag to move the zoomed image");
        Viewport.Cursor = new Avalonia.Input.Cursor(
            _isHandToolActive
                ? Avalonia.Input.StandardCursorType.Hand
                : Avalonia.Input.StandardCursorType.Arrow);
    }

    private void OnViewportPointerPressed(object? sender, Avalonia.Input.PointerPressedEventArgs e)
    {
        if (!_isHandToolActive || _viewportZoom <= MinimumViewportZoom)
            return;

        if (!e.GetCurrentPoint(Viewport).Properties.IsLeftButtonPressed)
            return;

        _isPanning = true;
        _panPointer = e.Pointer;
        _panStartPointer = e.GetPosition(Viewport);
        _panStartOffset = _viewportPanOffset;
        e.Pointer.Capture(Viewport);
        Viewport.Cursor = new Avalonia.Input.Cursor(Avalonia.Input.StandardCursorType.SizeAll);
        e.Handled = true;
    }

    private void OnViewportPointerWheelChanged(object? sender, Avalonia.Input.PointerWheelEventArgs e)
    {
        if (_isHandToolActive || e.Delta.Y == 0)
            return;

        Point pointerPosition = e.GetPosition(Viewport);
        double oldZoom = _viewportZoom;
        double factor = Math.Pow(ViewportZoomStep, e.Delta.Y);
        double newZoom = Math.Clamp(
            oldZoom * factor,
            MinimumViewportZoom,
            MaximumViewportZoom);

        if (Math.Abs(newZoom - oldZoom) < 0.0001)
            return;

        // Keep the image point beneath the pointer stationary while zooming.
        Vector pointerFromCenter = pointerPosition - new Point(
            Viewport.Bounds.Width / 2,
            Viewport.Bounds.Height / 2);
        Vector imagePointFromCenter = (pointerFromCenter - _viewportPanOffset) / oldZoom;

        _viewportZoom = newZoom;
        _viewportPanOffset = pointerFromCenter - imagePointFromCenter * newZoom;

        if (_viewportZoom == MinimumViewportZoom)
            _viewportPanOffset = default;

        ClampViewportPanOffset();
        UpdateViewportZoom();
        e.Handled = true;
    }

    private void OnViewportPointerMoved(object? sender, Avalonia.Input.PointerEventArgs e)
    {
        if (!_isPanning || _panPointer != e.Pointer)
            return;

        Point current = e.GetPosition(Viewport);
        Vector delta = current - _panStartPointer;
        _viewportPanOffset = _panStartOffset + delta;
        ClampViewportPanOffset();
        UpdateViewportZoom();
        e.Handled = true;
    }

    private void OnViewportPointerReleased(object? sender, Avalonia.Input.PointerReleasedEventArgs e)
    {
        if (!_isPanning || _panPointer != e.Pointer)
            return;

        _isPanning = false;
        _panPointer = null;
        e.Pointer.Capture(null);
        UpdateViewportCursor();
        e.Handled = true;
    }

    private void OnViewportPointerCaptureLost(object? sender, Avalonia.Input.PointerCaptureLostEventArgs e)
    {
        _isPanning = false;
        _panPointer = null;
        UpdateViewportCursor();
    }

    private void UpdateViewportCursor()
    {
        Viewport.Cursor = new Avalonia.Input.Cursor(
            _isPanning
                ? Avalonia.Input.StandardCursorType.SizeAll
                : _isHandToolActive
                    ? Avalonia.Input.StandardCursorType.Hand
                    : Avalonia.Input.StandardCursorType.Arrow);
    }

    private void ClampViewportPanOffset()
    {
        if (Viewport.Parent is not Control viewportHost)
            return;

        double maxX = Math.Max(0, (Viewport.Bounds.Width * _viewportZoom - viewportHost.Bounds.Width) / 2);
        double maxY = Math.Max(0, (Viewport.Bounds.Height * _viewportZoom - viewportHost.Bounds.Height) / 2);
        _viewportPanOffset = new Vector(
            Math.Clamp(_viewportPanOffset.X, -maxX, maxX),
            Math.Clamp(_viewportPanOffset.Y, -maxY, maxY));
    }

    private void ResetViewportZoom()
    {
        _viewportZoom = 1.0;
        _viewportPanOffset = default;
        UpdateViewportZoom();
    }

    private void UpdateViewportZoom()
    {
        Viewport.RenderTransformOrigin = RelativePoint.Center;
        var transform = new TransformGroup();
        transform.Children.Add(new ScaleTransform(_viewportZoom, _viewportZoom));
        transform.Children.Add(new TranslateTransform(_viewportPanOffset.X, _viewportPanOffset.Y));
        Viewport.RenderTransform = transform;
        ZoomLevelText.Text = $"{_viewportZoom * 100:0}%";
        ZoomOutButton.IsEnabled = _viewportZoom > MinimumViewportZoom;
        ZoomInButton.IsEnabled = _viewportZoom < MaximumViewportZoom;
        ResetViewButton.IsEnabled = _viewportZoom != 1.0 || _viewportPanOffset != default;
        HandToolButton.IsEnabled = _viewportZoom > MinimumViewportZoom;
    }

    private bool _controlPanelExpanded = true;
    private double _expandedControlPanelWidth = 380;

    private void ToggleControlPanel()
    {
        _controlPanelExpanded = !_controlPanelExpanded;

        if (_controlPanelExpanded)
        {
            MainContentGrid.ColumnDefinitions[0].Width = new GridLength(_expandedControlPanelWidth);
        }
        else
        {
            _expandedControlPanelWidth = Math.Clamp(ControlPanelBorder.Bounds.Width, 280, 620);
            MainContentGrid.ColumnDefinitions[0].Width = new GridLength(44);
        }

        ControlPanelContent.IsVisible = _controlPanelExpanded;
        ControlPanelSplitter.IsVisible = _controlPanelExpanded;
        ControlPanelBorder.Padding = _controlPanelExpanded ? new Thickness(10) : new Thickness(4);
        ToggleControlPanelButton.Content = _controlPanelExpanded ? "‹  Hide controls" : "›";
        ToggleControlPanelButton.HorizontalContentAlignment = _controlPanelExpanded
            ? Avalonia.Layout.HorizontalAlignment.Left
            : Avalonia.Layout.HorizontalAlignment.Center;
    }

    private bool CreateSimulation(int width, int height, uint seed)
    {
        WriteableBitmap newBitmap = new(
            new PixelSize(width, height),
            new Vector(96, 96),
            PixelFormat.Rgba8888,
            AlphaFormat.Unpremul);

        // Stop and join the previous owner before creating a replacement session.
        if (_worker is not null)
        {
            if (_snapshotHandler is not null)
                _worker.SnapshotPublished -= _snapshotHandler;
            _worker.Dispose();
            _worker = null;
            _snapshotHandler = null;
        }

        _bitmap?.Dispose();
        _bitmap = null;

        SimulationWorker? newWorker = null;
        long generation = Interlocked.Increment(ref _sessionGeneration);
        _snapshotMailbox.Reset(generation);
        try
        {
            newWorker = new SimulationWorker(
                new NativeLiveSimulationSessionFactory(),
                width,
                height,
                seed,
                _currentRate,
                _currentMinimumVelocity,
                _currentMaximumVelocity,
                generation);

            _worker = newWorker;
            _bitmap = newBitmap;
            _simulationWidth = width;
            _simulationHeight = height;
            _snapshotHandler = snapshot =>
            {
                if (ReferenceEquals(newWorker, _worker))
                    QueueSnapshot(snapshot);
            };
            newWorker.SnapshotPublished += _snapshotHandler;

            Viewport.Source = _bitmap;
            Viewport.InvalidateVisual();
            UpdateDimensionLabel();

            // The worker's constructor publishes before the UI can subscribe.
            _ = CaptureInitialSnapshotAsync(newWorker);
            return true;
        }
        catch
        {
            if (newWorker is not null)
                newWorker.Dispose();
            if (ReferenceEquals(newWorker, _worker))
                _worker = null;
            newBitmap.Dispose();
            _bitmap = null;
            throw;
        }
    }

    private async Task CaptureInitialSnapshotAsync(SimulationWorker worker)
    {
        try
        {
            SimulationWorkerSnapshot snapshot = await worker.CaptureSnapshotAsync();
            if (!_isClosing && ReferenceEquals(worker, _worker))
                QueueSnapshot(snapshot);
        }
        catch (Exception ex)
        {
            if (!_isClosing && ReferenceEquals(worker, _worker))
                StatusText.Text = $"Simulation initialization failed: {ex.Message}";
        }
    }

    private void QueueSnapshot(SimulationWorkerSnapshot snapshot)
    {
        Volatile.Write(ref _latestWorkerSnapshot, snapshot);
        if (_isClosing)
            return;

        if (!_snapshotMailbox.Publish(snapshot))
            return;

        if (Interlocked.Exchange(ref _snapshotDispatchPending, 1) == 0)
            Dispatcher.UIThread.Post(DrainPendingSnapshot);
    }

    private void DrainPendingSnapshot()
    {
        if (_isClosing)
        {
            _snapshotMailbox.Reset(Volatile.Read(ref _sessionGeneration));
            Interlocked.Exchange(ref _snapshotDispatchPending, 0);
            return;
        }

        _snapshotMailbox.TryTake(out SimulationWorkerSnapshot? snapshot);
        if (snapshot is not null)
            ApplySnapshotToUi(snapshot);

        Interlocked.Exchange(ref _snapshotDispatchPending, 0);

        // Close the race where a worker publishes after the exchange but before
        // the pending flag is cleared. At most one callback remains queued.
        if (_snapshotMailbox.HasPending &&
            Interlocked.Exchange(ref _snapshotDispatchPending, 1) == 0)
            Dispatcher.UIThread.Post(DrainPendingSnapshot);
    }

    private void ApplySnapshotToUi(SimulationWorkerSnapshot snapshot)
    {
        if (_isClosing || _bitmap is null ||
            snapshot.Generation != Volatile.Read(ref _sessionGeneration))
            return;

        if (snapshot.Error is not null)
        {
            StatusText.Text = $"SIMULATION FAULTED | {snapshot.Error.Message} | Press Reset to create a fresh session.";
            StartButton.Content = "▶ Start";
            return;
        }

        if (!SimulationFrameValidator.IsValid(snapshot, Volatile.Read(ref _sessionGeneration),
                _simulationWidth, _simulationHeight))
        {
            StatusText.Text = "Ignored an invalid simulation frame snapshot.";
            return;
        }

        long applicationStarted = System.Diagnostics.Stopwatch.GetTimestamp();
        byte[] frame = snapshot.RgbaFrame;
        using (var framebuffer = _bitmap.Lock())
        {
            int rowBytes = checked(_simulationWidth * 4);
            for (int y = 0; y < _simulationHeight; y++)
                Marshal.Copy(frame, y * snapshot.Stride,
                    IntPtr.Add(framebuffer.Address, y * framebuffer.RowBytes), rowBytes);
            Viewport.InvalidateVisual();
        }

        StartButton.Content = snapshot.State == SimulationWorkerState.Running ? "Ⅱ Pause" : "▶ Start";

        SimulationMetrics metrics = snapshot.Metrics;
        if (snapshot.State == SimulationWorkerState.Completed || metrics.Coverage >= CompletionCoverage)
        {
            StatusText.Text =
                $"COMPLETE | t = {metrics.SimulationTime:F2} s | Nuclei = {metrics.NucleusCount} | " +
                $"Coverage = {metrics.Coverage * 100:F2}% | Reset to run again";
        }
        else if (snapshot.State == SimulationWorkerState.Running)
        {
            StatusText.Text =
                $"RUNNING | t = {metrics.SimulationTime:F2} s | Nuclei = {metrics.NucleusCount} | " +
                $"Coverage = {metrics.Coverage * 100:F2}%";
        }
        else if (snapshot.State == SimulationWorkerState.Paused)
        {
            StatusText.Text =
                $"PAUSED | t = {metrics.SimulationTime:F2} s | Nuclei = {metrics.NucleusCount} | " +
                $"Coverage = {metrics.Coverage * 100:F2}%";
        }

        double applicationMilliseconds = System.Diagnostics.Stopwatch.GetElapsedTime(applicationStarted).TotalMilliseconds;
        _uiResponsiveness.RecordSnapshotApplied(snapshot.PublishedTimestamp, applicationMilliseconds, applicationStarted);
    }

    private void StartManagedBaselineCapture()
    {
        if (_managedBaselineStart is not null)
        {
            StatusText.Text = "A managed baseline capture is already running.";
            return;
        }

        SimulationWorkerSnapshot? snapshot = Volatile.Read(ref _latestWorkerSnapshot);
        if (_worker is null || _worker.State != SimulationWorkerState.Running ||
            snapshot?.Diagnostics is null || snapshot.Generation != Volatile.Read(ref _sessionGeneration))
        {
            StatusText.Text = "Start the simulation and wait for its first worker snapshot before capturing a baseline.";
            return;
        }

        _managedBaselineStart = new ManagedBaselineStart(
            DateTimeOffset.UtcNow,
            System.Diagnostics.Stopwatch.GetTimestamp(),
            snapshot.Generation,
            snapshot.Configuration,
            _simulationWidth,
            _simulationHeight,
            snapshot.Configuration.Seed,
            snapshot.Configuration.NucleationRate,
            snapshot.Configuration.MinimumVelocity,
            snapshot.Configuration.MaximumVelocity,
            GetSourceRevision(),
            snapshot.Diagnostics,
            _snapshotMailbox.Diagnostics,
            _uiResponsiveness.Diagnostics);
        CaptureBaselineButton.IsEnabled = false;
        _managedBaselineTimer.Start();
        StatusText.Text = "Capturing managed worker and UI baseline for 5 seconds. Keep the simulation running.";
    }

    private async Task FinishManagedBaselineCaptureAsync()
    {
        _managedBaselineTimer.Stop();
        ManagedBaselineStart? start = _managedBaselineStart;
        _managedBaselineStart = null;
        CaptureBaselineButton.IsEnabled = true;
        if (start is null)
            return;

        SimulationWorkerSnapshot? snapshot = Volatile.Read(ref _latestWorkerSnapshot);
        if (snapshot?.Diagnostics is null ||
            snapshot.Generation != start.Generation ||
            snapshot.Generation != Volatile.Read(ref _sessionGeneration) ||
            snapshot.Configuration != start.Configuration ||
            snapshot.State is not (SimulationWorkerState.Running or SimulationWorkerState.Completed))
        {
            StatusText.Text = "Baseline capture cancelled: the session/configuration changed or the worker was paused/stopped before the observation window ended.";
            return;
        }

        var observation = new ManagedWorkloadObservation(
            start.StartedUtc,
            DateTimeOffset.UtcNow,
            start.StartedTimestamp,
            System.Diagnostics.Stopwatch.GetTimestamp(),
            start.Width,
            start.Height,
            start.Seed,
            start.Rate,
            start.MinimumVelocity,
            start.MaximumVelocity,
            start.SourceRevision,
            start.Worker,
            snapshot.Diagnostics,
            start.Mailbox,
            _snapshotMailbox.Diagnostics,
            start.Ui,
            _uiResponsiveness.Diagnostics);

        try
        {
            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Save managed workload baseline",
                SuggestedFileName = $"MicrostructureStudio-managed-baseline-{start.Width}x{start.Height}.csv",
                DefaultExtension = "csv",
                FileTypeChoices = [new FilePickerFileType("CSV") { Patterns = ["*.csv"] }]
            });
            if (file is null)
            {
                StatusText.Text = "Managed baseline captured but not saved.";
                return;
            }

            await using Stream stream = await file.OpenWriteAsync();
            await using var writer = new StreamWriter(stream, new UTF8Encoding(false));
            await writer.WriteAsync(observation.ToCsv());
            StatusText.Text = "Managed worker/UI baseline exported. Worker throughput and UI presentation rate are separate.";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Managed baseline export failed: {ex.Message}";
        }
    }

    private static string GetSourceRevision()
    {
        string? version = typeof(MainWindow).Assembly
            .GetCustomAttributes(typeof(System.Reflection.AssemblyInformationalVersionAttribute), false)
            .Cast<System.Reflection.AssemblyInformationalVersionAttribute>()
            .FirstOrDefault()?.InformationalVersion;
        if (string.IsNullOrWhiteSpace(version))
            return "unavailable";

        int separator = version.IndexOf('+');
        return separator >= 0 ? version[(separator + 1)..] : version;
    }

    private async Task ApplyDimensionsAsync()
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

        _currentRate = rate;
        _currentMinimumVelocity = minV;
        _currentMaximumVelocity = maxV;
        _currentSeed = seed;

        try
        {
            // Preserve whether the user was actively running before replacing the session.
            SimulationWorkerSnapshot previous = _worker is null
                ? throw new InvalidOperationException("No active simulation worker.")
                : await _worker.CaptureSnapshotAsync();
            bool resumeAfterResize = SimulationResizePolicy.ShouldResume(previous.State);

            // Never block the UI thread while the previous worker finishes its owner-thread cleanup.
            await StopCurrentWorkerAsync();
            if (!CreateSimulation(width, height, seed))
            {
                StatusText.Text = "Could not allocate simulation at the requested resolution.";
                return;
            }

            SeedBox.Text = seed.ToString(CultureInfo.InvariantCulture);
            if (resumeAfterResize)
            {
                await _worker!.StartAsync();
                StatusText.Text = $"Running new simulation | Seed: {_currentSeed} | Domain: {width} × {height} px";
            }
            else
            {
                StatusText.Text = $"New run paused | Seed: {_currentSeed} | Domain: {width} × {height} px";
            }
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Could not create simulation: {ex.Message}";
        }
    }

    private void UpdateDimensionLabel() =>
        DimensionLabel.Text = $"{_simulationWidth} × {_simulationHeight} px";

    private async Task ApplyParametersAsync()
    {
        if (_worker is null)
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

        try
        {
            _currentSeed = seed;
            SeedBox.Text = seed.ToString(CultureInfo.InvariantCulture);
            _currentRate = rate;
            _currentMinimumVelocity = minV;
            _currentMaximumVelocity = maxV;

            // Parameter changes retain the historical behaviour: begin a fresh seeded run.
            await _worker.ConfigureAndResetAsync(_currentSeed, rate, minV, maxV, CreateRunConfiguration());
                StatusText.Text =
                $"New run configured | Seed: {_currentSeed} | Rate: {rate:G4} | Velocity: {minV:G4}–{maxV:G4} px/s";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Could not apply parameters: {ex.Message}";
        }
    }

    private async Task ToggleRunningAsync()
    {
        if (_worker is null)
            return;

        try
        {
            SimulationWorkerSnapshot current = await _worker.CaptureSnapshotAsync();
            if (current.Metrics.Coverage >= CompletionCoverage ||
                current.State == SimulationWorkerState.Completed)
            {
                StatusText.Text = "Simulation complete. Reset to start a new run.";
                return;
            }

            if (current.State == SimulationWorkerState.Running)
                await _worker.PauseAsync();
            else
                await _worker.StartAsync();
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Could not change simulation state: {ex.Message}";
        }
    }

    private async Task ResetSimulationAsync()
    {
        if (_worker is null)
            return;

        if (!TryReadSeed(out uint seed))
        {
            StatusText.Text = "Invalid seed. Enter an unsigned 32-bit integer.";
            return;
        }

        try
        {
            _currentSeed = seed;
            SeedBox.Text = seed.ToString(CultureInfo.InvariantCulture);
            if (_worker.State is SimulationWorkerState.Faulted or SimulationWorkerState.Stopped)
            {
                await StopCurrentWorkerAsync();
                if (!CreateSimulation(_simulationWidth, _simulationHeight, _currentSeed))
                    throw new InvalidOperationException("Could not create a replacement simulation session.");
                StatusText.Text = $"Recovered with a fresh paused session | Seed: {_currentSeed}";
                return;
            }
            await _worker.ResetAsync(_currentSeed, CreateRunConfiguration());
            StatusText.Text = $"Reset | Seed: {_currentSeed} | Domain: {_simulationWidth} × {_simulationHeight} px";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Reset failed: {ex.Message}";
        }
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

    private RunConfiguration CreateRunConfiguration() => new(
        1, _currentSeed, _simulationWidth, _simulationHeight,
        _currentRate, _currentMinimumVelocity, _currentMaximumVelocity, DateTimeOffset.UtcNow);

    private async Task CreateNewSeedAsync()
    {
        _currentSeed = unchecked((uint)Random.Shared.NextInt64(0, (long)uint.MaxValue + 1));
        SeedBox.Text = _currentSeed.ToString(CultureInfo.InvariantCulture);
        await ResetSimulationAsync();
    }

    private bool TryReadHistogramBins(out int areaBins, out int radiusBins, out string error)
    {
        areaBins = radiusBins = 0;
        error = string.Empty;
        if (!int.TryParse(AreaHistogramBinsBox.Text, NumberStyles.None, CultureInfo.InvariantCulture, out areaBins) ||
            !int.TryParse(RadiusHistogramBinsBox.Text, NumberStyles.None, CultureInfo.InvariantCulture, out radiusBins) ||
            areaBins < 1 || areaBins > 1000 || radiusBins < 1 || radiusBins > 1000)
        {
            error = "Histogram bin counts must be integers between 1 and 1000.";
            return false;
        }
        return true;
    }

    private async Task<AnalysisExportSnapshot> CaptureAnalysisSnapshotAsync()
    {
        if (_worker is null)
            throw new InvalidOperationException("No active simulation run is available for export.");

        if (!TryReadHistogramBins(out int areaBins, out int radiusBins, out string error))
            throw new InvalidOperationException(error);

        SimulationWorkerSnapshot snapshot = await _worker.CaptureSnapshotAsync(includeGrainAreas: true);
        RunConfiguration configuration = snapshot.Configuration;
        ulong[] areas = snapshot.GrainAreas ?? [];
        if (areas.Length != snapshot.Metrics.NucleusCount)
            throw new InvalidOperationException("Native grain count changed during export snapshot capture.");

        return ScientificDataExporter.CreateSnapshot(
            configuration,
            new RunMetrics(snapshot.Metrics.SimulationTime, snapshot.Metrics.NucleusCount, snapshot.Metrics.Coverage),
            snapshot.Width,
            snapshot.Height,
            areas,
            snapshot.TimeSteps.Count,
            GrainHistogramConfiguration.FixedCount(areaBins),
            GrainHistogramConfiguration.FixedCount(radiusBins));
    }

    private async Task ExportGrainCsvAsync()
    {
        try
        {
            AnalysisExportSnapshot snapshot = await CaptureAnalysisSnapshotAsync();
            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Export per-grain scientific data",
                SuggestedFileName = $"MicrostructureStudio-seed-{snapshot.Run.Configuration.Seed}-grains.csv",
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
        try
        {
            AnalysisExportSnapshot snapshot = await CaptureAnalysisSnapshotAsync();
            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Export scientific analysis",
                SuggestedFileName = $"MicrostructureStudio-seed-{snapshot.Run.Configuration.Seed}-analysis.json",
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
                FileTypeFilter = [new FilePickerFileType("JSON run records") { Patterns = ["*.json"] }]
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
        try
        {
            if (_worker is null)
                throw new InvalidOperationException("No active simulation run is available for export.");

            SimulationWorkerSnapshot snapshot = await _worker.CaptureSnapshotAsync();
            var record = new SimulationRunRecord(
                Configuration: snapshot.Configuration,
                TimeSteps: snapshot.TimeSteps.ToArray(),
                Metrics: new RunMetrics(
                    snapshot.Metrics.SimulationTime,
                    snapshot.Metrics.NucleusCount,
                    snapshot.Metrics.Coverage),
                ReproducibilityNote:
                    "The event stream is reproducible for the same seed, configuration, compatible native build/runtime, " +
                    "and identical final accumulated simulation time, independent of timestep partitioning. " +
                    "The recorded timestep sequence is retained for provenance. Bitwise identity across different " +
                    "compilers or standard-library implementations is not guaranteed.");

            var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
            {
                Title = "Export simulation run",
                SuggestedFileName = $"MicrostructureStudio-seed-{snapshot.Configuration.Seed}.json",
                DefaultExtension = "json",
                FileTypeChoices = [new FilePickerFileType("JSON") { Patterns = ["*.json"] }]
            });
            if (file is null)
                return;

            await using var output = await file.OpenWriteAsync();
            await JsonSerializer.SerializeAsync(output, record, new JsonSerializerOptions { WriteIndented = true });
            StatusText.Text = $"Run record exported | Seed: {snapshot.Configuration.Seed} | Steps: {snapshot.TimeSteps.Count}";
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Export failed: {ex.Message}";
        }
    }

    private async Task StopCurrentWorkerAsync()
    {
        SimulationWorker? worker = _worker;
        if (worker is null)
            return;

        if (_snapshotHandler is not null)
            worker.SnapshotPublished -= _snapshotHandler;
        _worker = null;
        _snapshotHandler = null;
        await worker.StopAsync();
    }

    private async Task CloseAfterWorkerStopsAsync()
    {
        _isClosing = true;
        _managedBaselineTimer.Stop();
        _managedBaselineStart = null;
        _snapshotMailbox.Reset(Volatile.Read(ref _sessionGeneration));
        try
        {
            await StopCurrentWorkerAsync();
        }
        catch (Exception ex)
        {
            StatusText.Text = $"Shutdown cleanup reported an error: {ex.Message}";
        }
        finally
        {
            _shutdownComplete = true;
            Dispatcher.UIThread.Post(Close);
        }
    }

    protected override void OnClosed(EventArgs e)
    {
        _isClosing = true;
        _snapshotMailbox.Reset(Volatile.Read(ref _sessionGeneration));
        Viewport.Source = null;
        _bitmap?.Dispose();
        _bitmap = null;
        base.OnClosed(e);
    }
}
