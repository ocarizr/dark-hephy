import jetbrains.buildServer.configs.kotlin.*
import jetbrains.buildServer.configs.kotlin.buildSteps.script

version = "2025.07"

project {
    buildType {
        id("DarkHephy_Preflight")
        name = "Dark Hephy Preflight"
        vcs {
            root(DslContext.settingsRoot)
            cleanCheckout = true
        }
        requirements {
            equals("darkhephy.engine", "ue5-linux")
        }
        steps {
            script {
                name = "Preflight"
                scriptContent = "darkhephy run preflight --out reports"
            }
        }
        artifactRules = "reports/** => preflight"
        features {
            feature {
                type = "xml-report-plugin"
                param("xmlReportParsing.reportType", "junit")
                param("xmlReportParsing.reportDirs", "reports/tests/*.xml")
            }
        }
    }
}
