// ============================================
// Cesium Globe Viewer
// ============================================

export class GlobeViewer {

    constructor(containerId) {

        this.containerId = containerId;

        this.viewer = null;

        this.stationEntities = new Map();

        this.satelliteEntity = null;

        this.trajectoryEntity = null;

        this.positionProperty = null;

        this.tickListener = null;

    }


    // ========================================
    // Initialize Cesium
    // ========================================

    async initialize() {

        if (!window.Cesium) {

            throw new Error(
                "CesiumJS를 불러오지 못했습니다."
            );

        }

        const C = window.Cesium;

        this.viewer = new C.Viewer(

            this.containerId,

            {

                animation: false,

                timeline: true,

                geocoder: false,

                homeButton: false,

                sceneModePicker: true,

                baseLayerPicker: false,

                navigationHelpButton: false,

                fullscreenButton: true,

                infoBox: false,

                selectionIndicator: true,

                baseLayer: false,

                terrainProvider:
                    new C.EllipsoidTerrainProvider(),

                shouldAnimate: false,

                automaticallyTrackDataSourceClocks: false

            }

        );

        this.viewer.scene.globe.baseColor =
            C.Color.fromCssColorString("#64748b");

        this.viewer.scene.globe.enableLighting =
            false;

        this.resetCamera();

        // Bundled Natural Earth II imagery.
        // No Cesium ion access token required.

        const imagery =
            await C.TileMapServiceImageryProvider.fromUrl(

                C.buildModuleUrl(
                    "Assets/Textures/NaturalEarthII"
                )

            );

        this.viewer.imageryLayers
            .addImageryProvider(imagery);

    }


    // ========================================
    // Reset Camera
    // ========================================

    resetCamera() {

        const C = window.Cesium;

        this.viewer.trackedEntity = undefined;

        this.viewer.camera.flyTo({

            destination: C.Cartesian3.fromDegrees(

                127.0,

                36.0,

                24000000

            ),

            duration: 1.2

        });

    }


    // ========================================
    // Add Observation Stations
    // ========================================

    renderStations(stations) {

        const C = window.Cesium;

        for (const entity of this.stationEntities.values()) {

            this.viewer.entities.remove(entity);

        }

        this.stationEntities.clear();

        for (const station of stations) {

            if (

                !Number.isFinite(station.latitudeDeg)

                || !Number.isFinite(station.longitudeDeg)

                || !Number.isFinite(station.altitudeKm)

            ) {

                continue;

            }

            const entity = this.viewer.entities.add({

                id: `station-${station.id}`,

                name: station.name,

                position: C.Cartesian3.fromDegrees(

                    station.longitudeDeg,

                    station.latitudeDeg,

                    station.altitudeKm * 1000

                ),

                point: {

                    pixelSize: 9,

                    color: C.Color.WHITE,

                    outlineColor:
                        C.Color.fromCssColorString("#2563eb"),

                    outlineWidth: 3

                },

                label: {

                    text: station.name,

                    font: "13px sans-serif",

                    fillColor: C.Color.WHITE,

                    showBackground: true,

                    backgroundColor:
                        C.Color.BLACK.withAlpha(0.65),

                    pixelOffset:
                        new C.Cartesian2(0, -22),

                    verticalOrigin:
                        C.VerticalOrigin.BOTTOM,

                    distanceDisplayCondition:
                        new C.DistanceDisplayCondition(
                            0,
                            12000000
                        )

                }

            });

            this.stationEntities.set(

                String(station.id),

                entity

            );

        }

    }


    // ========================================
    // Focus Observation Station
    // ========================================

    focusStation(station) {

        const C = window.Cesium;

        this.viewer.trackedEntity = undefined;

        this.viewer.selectedEntity =
            this.stationEntities.get(
                String(station.id)
            );

        this.viewer.camera.flyTo({

            destination: C.Cartesian3.fromDegrees(

                station.longitudeDeg,

                station.latitudeDeg,

                station.altitudeKm * 1000 + 1500000

            ),

            duration: 1.5

        });

    }


    // ========================================
    // Render Satellite Trajectory
    // ========================================

    renderTrajectory(trajectory) {

        const C = window.Cesium;

        const property =
            new C.SampledPositionProperty(

                C.ReferenceFrame.FIXED

            );

        const positions = [];

        const times = [];

        for (const sample of trajectory.samples) {

            const time =
                C.JulianDate.fromIso8601(
                    sample.timestampUtc
                );

            // Convert kilometers to meters.

            const position = new C.Cartesian3(

                sample.xKm * 1000,

                sample.yKm * 1000,

                sample.zKm * 1000

            );

            times.push(time);

            positions.push(position);

        }

        property.addSamples(
            times,
            positions
        );

        property.setInterpolationOptions({

            interpolationDegree: 1,

            interpolationAlgorithm:
                C.LinearApproximation

        });

        this.clearTrajectory();

        this.positionProperty = property;

        const start = times[0];

        const stop = times[times.length - 1];

        const accent =
            C.Color.fromCssColorString("#2563eb");


        // ====================================
        // Orbit Polyline
        // ====================================

        this.trajectoryEntity =
            this.viewer.entities.add({

                id: "satellite-trajectory",

                polyline: {

                    positions,

                    width: 2,

                    material: accent,

                    arcType: C.ArcType.NONE

                }

            });


        // ====================================
        // Satellite Entity
        // ====================================

        this.satelliteEntity =
            this.viewer.entities.add({

                id: "active-satellite",

                name: trajectory.satelliteName,

                availability:
                    new C.TimeIntervalCollection([

                        new C.TimeInterval({

                            start,

                            stop

                        })

                    ]),

                position: property,

                point: {

                    pixelSize: 12,

                    color: accent,

                    outlineColor: C.Color.WHITE,

                    outlineWidth: 2

                },

                label: {

                    text: trajectory.satelliteName,

                    font: "14px sans-serif",

                    fillColor: C.Color.WHITE,

                    showBackground: true,

                    backgroundColor:
                        C.Color.BLACK.withAlpha(0.65),

                    pixelOffset:
                        new C.Cartesian2(0, -24),

                    verticalOrigin:
                        C.VerticalOrigin.BOTTOM

                }

            });


        // ====================================
        // Simulation Clock
        // ====================================

        const clock = this.viewer.clock;

        clock.startTime = start.clone();

        clock.stopTime = stop.clone();

        clock.currentTime = start.clone();

        clock.clockRange = C.ClockRange.CLAMPED;

        clock.clockStep =
            C.ClockStep.SYSTEM_CLOCK_MULTIPLIER;

        clock.shouldAnimate = false;

        this.viewer.timeline.zoomTo(

            start,

            stop

        );

        this.viewer.selectedEntity =
            this.satelliteEntity;

        this.viewer.flyTo(
            this.trajectoryEntity,
            { duration: 1.2 }
        );

    }


    // ========================================
    // Simulation Time Controls
    // ========================================

    play() {

        if (this.positionProperty) {

            const C = window.Cesium;

            const clock = this.viewer.clock;

            if (
                C.JulianDate.greaterThanOrEquals(

                    clock.currentTime,

                    clock.stopTime

                )
            ) {

                this.restart();

            }

            clock.shouldAnimate = true;

        }

    }


    pause() {

        this.viewer.clock.shouldAnimate =
            false;

    }


    restart() {

        this.pause();

        this.viewer.clock.currentTime =
            this.viewer.clock.startTime.clone();

    }


    setSpeed(multiplier) {

        if (
            Number.isFinite(multiplier)
            && multiplier > 0
        ) {

            this.viewer.clock.multiplier =
                multiplier;

        }

    }


    // ========================================
    // Current Satellite Position
    // ========================================

    getCurrentState() {

        if (!this.positionProperty) {

            return null;

        }

        const C = window.Cesium;

        const time = this.viewer.clock.currentTime;

        const position =
            this.positionProperty.getValue(time);

        if (!position) {

            return null;

        }

        const cartographic =
            C.Ellipsoid.WGS84.cartesianToCartographic(
                position
            );

        if (!cartographic) {

            return null;

        }

        return {

            timestampUtc:
                C.JulianDate.toIso8601(time, 3),

            latitudeDeg:
                C.Math.toDegrees(cartographic.latitude),

            longitudeDeg:
                C.Math.toDegrees(cartographic.longitude),

            altitudeKm:
                cartographic.height / 1000,

            xKm: position.x / 1000,

            yKm: position.y / 1000,

            zKm: position.z / 1000

        };

    }


    // ========================================
    // Simulation Tick Listener
    // ========================================

    onTick(callback) {

        if (this.tickListener) {

            this.tickListener();

        }

        this.tickListener =
            this.viewer.clock.onTick.addEventListener(

                () => callback(
                    this.getCurrentState()
                )

            );

    }


    // ========================================
    // Clear Satellite Trajectory
    // ========================================

    clearTrajectory() {

        this.pause();

        this.viewer.selectedEntity = undefined;

        this.viewer.trackedEntity = undefined;

        if (this.satelliteEntity) {

            this.viewer.entities.remove(
                this.satelliteEntity
            );

        }

        if (this.trajectoryEntity) {

            this.viewer.entities.remove(
                this.trajectoryEntity
            );

        }

        this.satelliteEntity = null;

        this.trajectoryEntity = null;

        this.positionProperty = null;

    }


    // ========================================
    // Resource Cleanup
    // ========================================

    destroy() {

        if (this.tickListener) {

            this.tickListener();

            this.tickListener = null;

        }

        if (
            this.viewer
            && !this.viewer.isDestroyed()
        ) {

            this.viewer.destroy();

        }

        this.viewer = null;

    }

}