import { DashboardModel } from "../models/dashboardModel.js";

import { DashboardView } from "../views/dashboardView.js";


// ============================================
// Dashboard Controller
// ============================================

export class DashboardController {

    constructor() {

        this.model = new DashboardModel();

        this.view = new DashboardView();

        this.loading = false;

    }


    // ========================================
    // Refresh Dashboard
    // ========================================

    async refresh() {

        if (this.loading) {

            return;

        }

        this.loading = true;

        this.view.setLoading(true);

        try {

            const snapshot =
                await this.model.load();

            this.view.render(snapshot);

            if (snapshot.errors.length > 0) {

                console.warn(

                    "[ORBIT-Lab] 일부 대시보드 데이터 조회 실패",

                    snapshot.errors

                );

            } else {

                console.info(

                    "[ORBIT-Lab] 대시보드 데이터 조회 완료"

                );

            }

        } catch (error) {

            this.view.setText(

                "dashboard-error",

                "대시보드 데이터를 처리하는 중 오류가 발생했습니다."

            );

            this.view.setHidden(

                "dashboard-error",

                false

            );

            this.view.setText(

                "dashboard-updated",

                "대시보드 업데이트 실패"

            );

            console.error(

                "[ORBIT-Lab] Dashboard error",

                error

            );

        } finally {

            this.loading = false;

            this.view.setLoading(false);

        }

    }

}