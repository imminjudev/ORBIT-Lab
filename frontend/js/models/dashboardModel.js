import {
    satelliteApi,
    orbitalElementApi,
    astronomicalTargetApi,
    observationStationApi,
    analysisApi
} from "../api/orbitApi.js";


// ============================================
// Job Status
// ============================================

const JOB_STATUSES = [

    "PENDING",
    "RUNNING",
    "COMPLETED",
    "FAILED",
    "CANCELLED"

];


// ============================================
// Dashboard Model
// ============================================

export class DashboardModel {

    constructor() {

        this.data = {};

        this.errors = [];

    }


    // ========================================
    // Load Dashboard
    // ========================================

    async load() {

        const countQuery = {

            page: 0,

            size: 1

        };

        const requests = {

            satellites: () =>
                satelliteApi.list(countQuery),

            orbitalElements: () =>
                orbitalElementApi.list(countQuery),

            targets: () =>
                astronomicalTargetApi.list(countQuery),

            stations: () =>
                observationStationApi.list(countQuery),

            recentJobs: () =>
                analysisApi.listJobs({

                    page: 0,

                    size: 5

                }),

            latestResult: () =>
                analysisApi.listResults({

                    page: 0,

                    size: 1,

                    analysisType: "ASTRONOMY_INTERFERENCE"

                })

        };

        JOB_STATUSES.forEach(status => {

            requests[status] = () =>
                analysisApi.listJobs({

                    ...countQuery,

                    status

                });

        });

        const entries =
            Object.entries(requests);

        const responses = await Promise.allSettled(

            entries.map(
                ([, request]) =>
                    Promise.resolve().then(request)
            )

        );

        this.data = {};

        this.errors = [];

        responses.forEach((response, index) => {

            const key = entries[index][0];

            if (response.status === "fulfilled") {

                this.data[key] = response.value;

            } else {

                this.data[key] = null;

                this.errors.push({

                    key,

                    error: response.reason

                });

            }

        });

        return this.getSnapshot();

    }


    // ========================================
    // Read Count
    // ========================================

    getCount(key) {

        const count =
            this.data[key]?.totalElements;

        return Number.isSafeInteger(count)
            && count >= 0

            ? count

            : null;

    }


    // ========================================
    // Read Page Content
    // ========================================

    getContent(key) {

        const content =
            this.data[key]?.content;

        return Array.isArray(content)

            ? content

            : null;

    }


    // ========================================
    // Dashboard Snapshot
    // ========================================

    getSnapshot() {

        const latestResults =
            this.getContent("latestResult");

        return {

            resources: {

                satellites:
                    this.getCount("satellites"),

                orbitalElements:
                    this.getCount("orbitalElements"),

                targets:
                    this.getCount("targets"),

                stations:
                    this.getCount("stations")

            },

            jobs: {

                total:
                    this.getCount("recentJobs"),

                pending:
                    this.getCount("PENDING"),

                running:
                    this.getCount("RUNNING"),

                completed:
                    this.getCount("COMPLETED"),

                failed:
                    this.getCount("FAILED"),

                cancelled:
                    this.getCount("CANCELLED")

            },

            recentJobs:
                this.getContent("recentJobs"),

            latestResult:
                latestResults?.[0] ?? null,

            latestResultAvailable:
                latestResults !== null,

            errors:
                [...this.errors],

            updatedAt:
                new Date().toISOString()

        };

    }

}